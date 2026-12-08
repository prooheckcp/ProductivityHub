// A local mock HTTP server for net tests: cpp-httplib on 127.0.0.1, port 0
// (OS-assigned; never 51820), with per-route handlers and a request log.
#pragma once

#include <httplib.h>

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace shiba::test {

struct RecordedRequest {
  std::string method;
  std::string path;    // without the query
  std::string target;  // raw request target, with the query
  std::string body;
  httplib::Headers headers;
  httplib::Params params;
  std::string header(const std::string& name) const {
    auto it = headers.find(name);
    return it == headers.end() ? std::string() : it->second;
  }
  std::string param(const std::string& name) const {
    auto it = params.find(name);
    return it == params.end() ? std::string() : it->second;
  }
  bool hasParam(const std::string& name) const { return params.find(name) != params.end(); }
};

class MockServer {
 public:
  using Handler = std::function<void(const httplib::Request&, httplib::Response&)>;

  MockServer() {
    auto dispatch = [this](const httplib::Request& req, httplib::Response& res) {
      Handler h;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        log_.push_back({req.method, req.path, req.target, req.body, req.headers, req.params});
        auto it = routes_.find(req.method + " " + req.path);
        if (it != routes_.end()) h = it->second;
      }
      if (h) h(req, res);
      else res.status = 404;
    };
    server_.Get(".*", dispatch);
    server_.Post(".*", dispatch);
    server_.Put(".*", dispatch);
    server_.Patch(".*", dispatch);
    server_.Delete(".*", dispatch);
    port_ = server_.bind_to_any_port("127.0.0.1");
    thread_ = std::thread([this] { server_.listen_after_bind(); });
    server_.wait_until_ready();
  }
  ~MockServer() { stop(); }

  void stop() {
    server_.stop();
    if (thread_.joinable()) thread_.join();
  }

  void on(const std::string& method, const std::string& path, Handler h) {
    std::lock_guard<std::mutex> lock(mutex_);
    routes_[method + " " + path] = std::move(h);
  }
  // Convenience: fixed JSON (or any) response.
  void reply(const std::string& method, const std::string& path, int status, const std::string& body,
             const std::string& contentType = "application/json") {
    on(method, path, [=](const httplib::Request&, httplib::Response& res) {
      res.status = status;
      if (!body.empty()) res.set_content(body, contentType);
    });
  }

  int port() const { return port_; }
  std::string url() const { return "http://127.0.0.1:" + std::to_string(port_); }

  std::vector<RecordedRequest> requests() {
    std::lock_guard<std::mutex> lock(mutex_);
    return log_;
  }
  std::vector<RecordedRequest> requests(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<RecordedRequest> out;
    for (const auto& r : log_)
      if (r.path == path) out.push_back(r);
    return out;
  }
  size_t count(const std::string& path) { return requests(path).size(); }
  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    log_.clear();
  }

 private:
  httplib::Server server_;
  std::thread thread_;
  int port_ = 0;
  std::mutex mutex_;
  std::map<std::string, Handler> routes_;
  std::vector<RecordedRequest> log_;
};

// A port nothing listens on: bind an ephemeral port, then close it.
inline int closedPort() {
  // A bound-but-never-run httplib server keeps its listening socket open, so
  // run it and stop it: stop() closes the socket and the port refuses.
  httplib::Server s;
  int port = s.bind_to_any_port("127.0.0.1");
  std::thread t([&s] { s.listen_after_bind(); });
  s.wait_until_ready();
  s.stop();
  t.join();
  return port;
}

// A controllable clock for pacing tests.
struct FakeClock {
  std::atomic<int64_t> t{1'780'000'000'000};  // 2026-05-28
  int64_t operator()() const { return t.load(); }
  void advance(int64_t ms) { t += ms; }
};

}  // namespace shiba::test
