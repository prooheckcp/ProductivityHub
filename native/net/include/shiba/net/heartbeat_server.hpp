// The local HTTP server the VS Code extension (vscode-extension/src/extension.ts)
// talks to: the HTTP part of src/main/codeTracker.ts, on cpp-httplib.
//
// Wire protocol (identical status codes, Content-Type and bodies to Node):
//   POST /heartbeat  {"filePath","fileName","projectName","language"}
//                    204, no body             accepted
//                    400 "Missing filePath/language"
//                    400 "<JS error text>"    body is not JSON / not an object
//   GET  /ping            200 application/json {"ok":true}
//   GET  /stats/last24h   200 application/json {"totalMs":<n>}
//   anything else (other methods, query strings, paths) 404, empty body.
// No CORS headers (the TS sends none). Bound to 127.0.0.1 only.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace httplib {
class Server;
}

namespace shiba::net {

inline constexpr int kDefaultCodeTrackerPort = 51820;  // shared/codeTrackerConfig.ts

struct Heartbeat {
  std::string filePath;
  std::string fileName;  // falls back to the last path segment of filePath
  std::optional<std::string> projectName;
  std::string language;  // the editor's languageId, unresolved
};

struct HeartbeatHandlers {
  // Runs on the server thread; must be thread-safe (core-logic's code tracker).
  std::function<void(const Heartbeat&)> onHeartbeat;
  // Total coding time in the last 24 h including the live session.
  std::function<int64_t()> last24hMs;
};

class HeartbeatServer {
 public:
  explicit HeartbeatServer(HeartbeatHandlers handlers);
  ~HeartbeatServer();
  HeartbeatServer(const HeartbeatServer&) = delete;
  HeartbeatServer& operator=(const HeartbeatServer&) = delete;

  // Binds 127.0.0.1:<port> (0 = any free port; tests must use 0) and serves on
  // its own thread. Returns false when the port cannot be bound.
  bool start(int port = kDefaultCodeTrackerPort);
  void stop();
  bool running() const { return running_.load(); }
  int port() const { return port_; }

 private:
  HeartbeatHandlers handlers_;
  std::unique_ptr<httplib::Server> server_;
  std::thread thread_;
  std::atomic<bool> running_{false};
  int port_ = 0;
};

// The request handling, independent of the socket: the response for one
// request. Exposed for protocol tests.
struct HeartbeatHttpResponse {
  int status = 404;
  std::optional<std::string> contentType;
  std::string body;
};
HeartbeatHttpResponse handleHeartbeatRequest(const std::string& method, const std::string& target,
                                             const std::string& body, const HeartbeatHandlers& handlers);

}  // namespace shiba::net
