// HTTP client on libcurl. One instance is shared by every net/ client (the app
// creates it and passes a shared_ptr around). It is thread-safe: `send()` blocks
// the calling worker thread; `sendAsync()` runs the request on the client's own
// worker threads. Connections, DNS results and TLS sessions are shared between
// requests. Nothing here throws: failures come back in HttpResponse.
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <atomic>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace shiba::net {

enum class HttpMethod { Get, Post, Put, Patch, Delete, Head };

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;

struct HttpRequest {
  HttpMethod method = HttpMethod::Get;
  std::string url;
  HttpHeaders headers;
  std::string body;  // raw bytes: JSON text, a form, or a binary upload
  long timeoutMs = 30000;
  long connectTimeoutMs = 10000;
  // When set and it becomes true, the transfer is aborted (used to stop a long
  // upload when the app quits).
  const std::atomic<bool>* cancel = nullptr;

  HttpRequest() = default;
  HttpRequest(HttpMethod m, std::string u) : method(m), url(std::move(u)) {}

  // Adds a header (replacing one with the same name, case-insensitively).
  HttpRequest& header(const std::string& name, const std::string& value);
  // Sets a JSON body and `Content-Type: application/json` unless one is set.
  HttpRequest& json(const nlohmann::json& value);
  std::optional<std::string> headerValue(std::string_view name) const;
};

struct HttpResponse {
  int status = 0;          // 0 when no HTTP response arrived
  std::string statusText;  // reason phrase from the status line ("" on HTTP/2)
  HttpHeaders headers;     // names lower-cased, in arrival order
  std::string body;
  std::string error;       // libcurl error text; empty when a response arrived

  bool ok() const { return error.empty() && status >= 200 && status < 300; }
  // No HTTP response at all: DNS failure, refused connection, timeout, TLS error.
  bool networkError() const { return !error.empty() || status == 0; }
  std::optional<std::string> header(std::string_view name) const;
  // The body parsed as JSON; nullopt when it is empty or not JSON.
  std::optional<nlohmann::json> json() const;
};

class HttpClient {
 public:
  explicit HttpClient(int workerThreads = 4);
  ~HttpClient();
  HttpClient(const HttpClient&) = delete;
  HttpClient& operator=(const HttpClient&) = delete;

  // Blocking. Safe to call from any thread at the same time.
  HttpResponse send(const HttpRequest& request) const;
  // Runs on one of the client's worker threads; `done` is called there too
  // (hop to the UI thread with core::MainQueue::post if needed).
  void sendAsync(HttpRequest request, std::function<void(HttpResponse)> done);

 private:
  struct Shared;
  std::unique_ptr<Shared> shared_;

  void workerLoop();
  int workerCount_;
  std::mutex queueMutex_;
  std::condition_variable queueCv_;
  std::deque<std::function<void()>> queue_;
  std::vector<std::thread> workers_;
  bool stopping_ = false;
};

std::string_view methodName(HttpMethod m);

// Sends `requestBytes` verbatim over a plain TCP connection to host:port and
// returns the raw HTTP/1.1 response bytes (status line, headers, body; reads
// until Content-Length / the chunked terminator / close). For protocol checks
// against the local heartbeat server; empty optional on connection failure.
std::optional<std::string> rawHttpExchange(const std::string& host, int port, const std::string& requestBytes,
                                           long timeoutMs = 3000);

}  // namespace shiba::net
