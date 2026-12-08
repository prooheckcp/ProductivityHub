#include "shiba/net/heartbeat_server.hpp"

#include <httplib.h>

#include "socket_options.hpp"

#include <cmath>

#include <nlohmann/json.hpp>

namespace shiba::net {

namespace {

constexpr size_t kMaxBody = 1'000'000;  // readBody(): "Payload too large" past this

bool isJsWhitespace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// String(error) for the SyntaxError JSON.parse throws in V8 (Node 20), for the
// common cases. Only the 400 status matters to the extension.
std::string jsonSyntaxError(const std::string& body, const nlohmann::json::parse_error& e) {
  bool blank = true;
  for (char c : body)
    if (!isJsWhitespace(c)) blank = false;
  std::string what = e.what();
  if (blank || what.find("unexpected end of input") != std::string::npos ||
      (what.find("end of input") != std::string::npos && what.find("expected end of input") == std::string::npos))
    return "SyntaxError: Unexpected end of JSON input";
  size_t pos = e.byte > 0 ? e.byte - 1 : 0;
  if (pos >= body.size()) return "SyntaxError: Unexpected end of JSON input";
  if (what.find("missing closing quote") != std::string::npos)
    return "SyntaxError: Unterminated string in JSON at position " + std::to_string(body.size());
  if (what.find("expected end of input") != std::string::npos)
    return "SyntaxError: Unexpected non-whitespace character after JSON at position " + std::to_string(pos);
  std::string context;
  if (body.size() <= 20) {
    context = "\"" + body + "\"";
  } else {
    size_t start = pos >= 10 ? pos - 10 : 0;
    size_t end = std::min(body.size(), pos + 10);
    context = (start > 0 ? "...\"" : "\"") + body.substr(start, end - start) + (end < body.size() ? "\"..." : "\"");
  }
  return std::string("SyntaxError: Unexpected token '") + body[pos] + "', " + context + " is not valid JSON";
}

// JavaScript truthiness of a JSON value (undefined = absent).
bool truthy(const nlohmann::json* v) {
  if (!v || v->is_null()) return false;
  if (v->is_boolean()) return v->get<bool>();
  if (v->is_string()) return !v->get_ref<const std::string&>().empty();
  if (v->is_number()) {
    double d = v->get<double>();
    return d != 0 && !std::isnan(d);
  }
  return true;  // objects and arrays
}

// String(value) for the primitive cases; objects fall back to JSON.
std::string jsString(const nlohmann::json& v) {
  if (v.is_string()) return v.get<std::string>();
  if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
  if (v.is_number_integer()) return std::to_string(v.get<int64_t>());
  if (v.is_number_unsigned()) return std::to_string(v.get<uint64_t>());
  if (v.is_number()) {
    double d = v.get<double>();
    if (d == std::floor(d) && std::fabs(d) < 1e15) return std::to_string(static_cast<int64_t>(d));
    return v.dump();
  }
  if (v.is_object()) return "[object Object]";
  return v.dump();
}

const nlohmann::json* field(const nlohmann::json& obj, const char* key) {
  if (!obj.is_object()) return nullptr;
  auto it = obj.find(key);
  return it == obj.end() ? nullptr : &*it;
}

}  // namespace

HeartbeatHttpResponse handleHeartbeatRequest(const std::string& method, const std::string& target, const std::string& body,
                                             const HeartbeatHandlers& handlers) {
  HeartbeatHttpResponse res;
  if (method == "POST" && target == "/heartbeat") {
    res.status = 400;
    if (body.size() > kMaxBody) {
      res.body = "Error: Payload too large";
      return res;
    }
    nlohmann::json payload;
    try {
      payload = nlohmann::json::parse(body);
    } catch (const nlohmann::json::parse_error& e) {
      res.body = jsonSyntaxError(body, e);
      return res;
    } catch (const std::exception&) {
      res.body = "SyntaxError: Unexpected end of JSON input";
      return res;
    }
    if (payload.is_null()) {
      res.body = "TypeError: Cannot read properties of null (reading 'filePath')";
      return res;
    }
    const nlohmann::json* filePath = field(payload, "filePath");
    const nlohmann::json* language = field(payload, "language");
    if (!truthy(filePath) || !truthy(language)) {
      res.body = "Missing filePath/language";
      return res;
    }
    Heartbeat hb;
    const nlohmann::json* fileName = field(payload, "fileName");
    if (truthy(fileName)) {
      hb.fileName = jsString(*fileName);
    } else if (filePath->is_string()) {
      // payload.filePath.split(/[\\/]/).pop() || payload.filePath
      const std::string& p = filePath->get_ref<const std::string&>();
      auto slash = p.find_last_of("\\/");
      std::string last = slash == std::string::npos ? p : p.substr(slash + 1);
      hb.fileName = last.empty() ? p : last;
    } else {
      res.body = "TypeError: payload.filePath.split is not a function";
      return res;
    }
    hb.filePath = jsString(*filePath);
    const nlohmann::json* project = field(payload, "projectName");
    if (project && !project->is_null()) hb.projectName = jsString(*project);
    hb.language = jsString(*language);
    try {
      if (handlers.onHeartbeat) handlers.onHeartbeat(hb);
    } catch (const std::exception& e) {
      res.body = std::string("Error: ") + e.what();
      return res;
    }
    res.status = 204;
    return res;
  }
  if (method == "GET" && target == "/ping") {
    res.status = 200;
    res.contentType = "application/json";
    res.body = R"({"ok":true})";
    return res;
  }
  if (method == "GET" && target == "/stats/last24h") {
    int64_t total = 0;
    try {
      total = handlers.last24hMs ? handlers.last24hMs() : 0;
    } catch (...) {
      res.status = 500;
      return res;
    }
    res.status = 200;
    res.contentType = "application/json";
    res.body = nlohmann::json{{"totalMs", total}}.dump();
    return res;
  }
  res.status = 404;
  return res;
}

HeartbeatServer::HeartbeatServer(HeartbeatHandlers handlers) : handlers_(std::move(handlers)) {}

HeartbeatServer::~HeartbeatServer() { stop(); }

bool HeartbeatServer::start(int port) {
  if (running_.load()) return true;
  server_ = std::make_unique<httplib::Server>();
  server_->set_socket_options(detail::exclusiveListenSocketOptions);
  // Big enough that readBody()'s own 1,000,000-character limit answers first.
  server_->set_payload_max_length(4 * kMaxBody);
  auto handler = [this](const httplib::Request& req, httplib::Response& res) {
    HeartbeatHttpResponse r = handleHeartbeatRequest(req.method, req.target, req.body, handlers_);
    res.status = r.status;
    res.body = r.body;
    if (r.contentType) res.set_header("Content-Type", *r.contentType);
  };
  // codeTracker.ts writes its 400 bodies with no Content-Type; cpp-httplib adds
  // "text/plain" to any body without one. Nothing here sends text/plain on
  // purpose, so take it back out.
  server_->set_post_routing_handler([](const httplib::Request&, httplib::Response& res) {
    if (res.get_header_value("Content-Type") == "text/plain") res.headers.erase("Content-Type");
  });
  // Every method and path goes to one handler, which matches the exact request
  // target like Node's `req.url ===` (so "/ping?x=1" is a 404, as in the TS).
  server_->Get(".*", handler);
  server_->Post(".*", handler);
  server_->Put(".*", handler);
  server_->Patch(".*", handler);
  server_->Delete(".*", handler);
  server_->Options(".*", handler);

  int bound = -1;
  if (port == 0) {
    bound = server_->bind_to_any_port("127.0.0.1");
  } else if (server_->bind_to_port("127.0.0.1", port)) {
    bound = port;
  }
  if (bound <= 0) {
    server_.reset();
    return false;
  }
  port_ = bound;
  running_.store(true);
  thread_ = std::thread([this] { server_->listen_after_bind(); });
  server_->wait_until_ready();
  return true;
}

void HeartbeatServer::stop() {
  if (server_) server_->stop();
  if (thread_.joinable()) thread_.join();
  server_.reset();
  running_.store(false);
}

}  // namespace shiba::net
