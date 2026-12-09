#include "shiba/net/http.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <thread>

namespace shiba::net {

namespace {

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

bool iequals(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

std::string trim(std::string_view s) {
  size_t b = 0, e = s.size();
  while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
  while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
  return std::string(s.substr(b, e - b));
}

void globalInit() {
  static std::once_flag once;
  std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

size_t writeBody(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* out = static_cast<std::string*>(userdata);
  out->append(ptr, size * nmemb);
  return size * nmemb;
}

size_t writeHeader(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* res = static_cast<HttpResponse*>(userdata);
  std::string_view line(ptr, size * nmemb);
  if (line.substr(0, 5) == "HTTP/") {
    // A new status line (redirect, 100 Continue): start over.
    res->headers.clear();
    std::string l = trim(line);
    auto sp1 = l.find(' ');
    if (sp1 != std::string::npos) {
      auto sp2 = l.find(' ', sp1 + 1);
      res->statusText = sp2 == std::string::npos ? std::string() : l.substr(sp2 + 1);
    }
    return size * nmemb;
  }
  auto colon = line.find(':');
  if (colon != std::string_view::npos) {
    res->headers.emplace_back(lower(trim(line.substr(0, colon))), trim(line.substr(colon + 1)));
  }
  return size * nmemb;
}

}  // namespace

std::string_view methodName(HttpMethod m) {
  switch (m) {
    case HttpMethod::Get: return "GET";
    case HttpMethod::Post: return "POST";
    case HttpMethod::Put: return "PUT";
    case HttpMethod::Patch: return "PATCH";
    case HttpMethod::Delete: return "DELETE";
    case HttpMethod::Head: return "HEAD";
  }
  return "GET";
}

HttpRequest& HttpRequest::header(const std::string& name, const std::string& value) {
  for (auto& [k, v] : headers) {
    if (iequals(k, name)) {
      v = value;
      return *this;
    }
  }
  headers.emplace_back(name, value);
  return *this;
}

HttpRequest& HttpRequest::json(const nlohmann::json& value) {
  body = value.dump();
  if (!headerValue("Content-Type")) headers.emplace_back("Content-Type", "application/json");
  return *this;
}

std::optional<std::string> HttpRequest::headerValue(std::string_view name) const {
  for (const auto& [k, v] : headers)
    if (iequals(k, name)) return v;
  return std::nullopt;
}

std::optional<std::string> HttpResponse::header(std::string_view name) const {
  for (const auto& [k, v] : headers)
    if (iequals(k, name)) return v;
  return std::nullopt;
}

std::optional<nlohmann::json> HttpResponse::json() const {
  if (body.empty()) return std::nullopt;
  auto parsed = nlohmann::json::parse(body, nullptr, false);
  if (parsed.is_discarded()) return std::nullopt;
  return parsed;
}

// Connection cache, DNS cache and TLS sessions shared by every easy handle.
struct HttpClient::Shared {
  CURLSH* share = nullptr;
  std::array<std::mutex, CURL_LOCK_DATA_LAST> locks;

  Shared() {
    share = curl_share_init();
    if (!share) return;
    curl_share_setopt(share, CURLSHOPT_LOCKFUNC, &Shared::lock);
    curl_share_setopt(share, CURLSHOPT_UNLOCKFUNC, &Shared::unlock);
    curl_share_setopt(share, CURLSHOPT_USERDATA, this);
    curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
    curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
    curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
  }
  ~Shared() {
    if (share) curl_share_cleanup(share);
  }
  static void lock(CURL*, curl_lock_data data, curl_lock_access, void* userptr) {
    auto* self = static_cast<Shared*>(userptr);
    if (data >= 0 && data < CURL_LOCK_DATA_LAST) self->locks[data].lock();
  }
  static void unlock(CURL*, curl_lock_data data, void* userptr) {
    auto* self = static_cast<Shared*>(userptr);
    if (data >= 0 && data < CURL_LOCK_DATA_LAST) self->locks[data].unlock();
  }
};

HttpClient::HttpClient(int workerThreads) : workerCount_(std::max(1, workerThreads)) {
  globalInit();
  shared_ = std::make_unique<Shared>();
}

HttpClient::~HttpClient() {
  {
    std::lock_guard<std::mutex> lock(queueMutex_);
    stopping_ = true;
  }
  queueCv_.notify_all();
  for (auto& t : workers_)
    if (t.joinable()) t.join();
}

HttpResponse HttpClient::send(const HttpRequest& request) const {
  HttpResponse res;
  try {
    CURL* curl = curl_easy_init();
    if (!curl) {
      res.error = "curl_easy_init failed";
      return res;
    }
    char errbuf[CURL_ERROR_SIZE] = {0};
    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, request.timeoutMs);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, request.connectTimeoutMs);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &writeBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, &writeHeader);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &res);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "ShibaTrack/2 (native)");
    if (shared_ && shared_->share) curl_easy_setopt(curl, CURLOPT_SHARE, shared_->share);
    if (request.cancel) {
      curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
      curl_easy_setopt(curl, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool>*>(request.cancel));
      curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION,
                       +[](void* flag, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int {
                         return static_cast<std::atomic<bool>*>(flag)->load() ? 1 : 0;
                       });
    }

    switch (request.method) {
      case HttpMethod::Get:
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
        break;
      case HttpMethod::Head:
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
        break;
      case HttpMethod::Post:
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        break;
      default:
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, std::string(methodName(request.method)).c_str());
        break;
    }
    const bool hasBody = request.method != HttpMethod::Get && request.method != HttpMethod::Head;
    if (hasBody && (request.method == HttpMethod::Post || !request.body.empty())) {
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.data());
    }

    curl_slist* headers = nullptr;
    bool hasContentType = false;
    for (const auto& [k, v] : request.headers) {
      if (iequals(k, "content-type")) hasContentType = true;
      std::string line = k + ": " + v;
      headers = curl_slist_append(headers, line.c_str());
    }
    // libcurl would otherwise default POST bodies to a form content type.
    if (hasBody && !hasContentType && !request.body.empty())
      headers = curl_slist_append(headers, "Content-Type: application/octet-stream");
    headers = curl_slist_append(headers, "Expect:");  // no 100-continue round trip
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    CURLcode rc = curl_easy_perform(curl);
    if (rc == CURLE_OK) {
      long code = 0;
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
      res.status = static_cast<int>(code);
    } else {
      res.status = 0;
      res.error = errbuf[0] ? std::string(errbuf) : std::string(curl_easy_strerror(rc));
      if (res.error.empty()) res.error = "request failed";
      res.headers.clear();
      res.body.clear();
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
  } catch (const std::exception& e) {
    res = HttpResponse{};
    res.error = e.what();
  } catch (...) {
    res = HttpResponse{};
    res.error = "unknown error";
  }
  return res;
}

void HttpClient::sendAsync(HttpRequest request, std::function<void(HttpResponse)> done) {
  std::lock_guard<std::mutex> lock(queueMutex_);
  if (stopping_) return;
  if (workers_.empty()) {
    for (int i = 0; i < workerCount_; ++i) workers_.emplace_back([this] { workerLoop(); });
  }
  queue_.emplace_back([this, req = std::move(request), cb = std::move(done)]() {
    HttpResponse res = send(req);
    if (cb) {
      try {
        cb(std::move(res));
      } catch (...) {
        // A throwing callback must not take the worker down.
      }
    }
  });
  queueCv_.notify_one();
}

void HttpClient::workerLoop() {
  for (;;) {
    std::function<void()> job;
    {
      std::unique_lock<std::mutex> lock(queueMutex_);
      queueCv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (stopping_) return;
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    job();
  }
}

namespace {

// True once `raw` holds a complete HTTP/1.1 response.
bool responseComplete(const std::string& raw) {
  auto headerEnd = raw.find("\r\n\r\n");
  if (headerEnd == std::string::npos) return false;
  std::string head = lower(raw.substr(0, headerEnd));
  const size_t bodyStart = headerEnd + 4;
  int status = 0;
  if (head.size() > 12) status = std::atoi(head.c_str() + 9);
  if (status == 204 || status == 304 || (status >= 100 && status < 200)) return true;
  auto cl = head.find("\r\ncontent-length:");
  if (cl != std::string::npos) {
    size_t len = static_cast<size_t>(std::atoll(head.c_str() + cl + 17));
    return raw.size() >= bodyStart + len;
  }
  if (head.find("transfer-encoding: chunked") != std::string::npos)
    return raw.find("\r\n0\r\n\r\n", headerEnd) != std::string::npos || raw.compare(bodyStart, 5, "0\r\n\r\n") == 0;
  return false;  // read until close
}

}  // namespace

std::optional<std::string> rawHttpExchange(const std::string& host, int port, const std::string& requestBytes,
                                           long timeoutMs) {
  globalInit();
  CURL* curl = curl_easy_init();
  if (!curl) return std::nullopt;
  std::string url = "http://" + host + ":" + std::to_string(port) + "/";
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 1L);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, timeoutMs);
  if (curl_easy_perform(curl) != CURLE_OK) {
    curl_easy_cleanup(curl);
    return std::nullopt;
  }
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  size_t sentTotal = 0;
  while (sentTotal < requestBytes.size()) {
    size_t n = 0;
    CURLcode rc = curl_easy_send(curl, requestBytes.data() + sentTotal, requestBytes.size() - sentTotal, &n);
    if (rc == CURLE_AGAIN) {
      if (std::chrono::steady_clock::now() > deadline) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      continue;
    }
    if (rc != CURLE_OK) break;
    sentTotal += n;
  }
  std::string raw;
  char buf[4096];
  while (std::chrono::steady_clock::now() < deadline && !responseComplete(raw)) {
    size_t n = 0;
    CURLcode rc = curl_easy_recv(curl, buf, sizeof buf, &n);
    if (rc == CURLE_AGAIN) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      continue;
    }
    if (rc != CURLE_OK || n == 0) break;  // error or closed
    raw.append(buf, n);
  }
  curl_easy_cleanup(curl);
  return raw;
}

}  // namespace shiba::net
