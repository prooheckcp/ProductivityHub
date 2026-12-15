// Protocol tests for the heartbeat server. The request bytes were recorded from
// the published VS Code extension's request code (vscode-extension/src/
// extension.ts, Node 20 http.request) and the expected response bodies from
// src/main/codeTracker.ts's handleRequest running under Node, both on port 0.
#include <doctest/doctest.h>

#include <cctype>
#include <mutex>
#include <optional>
#include <vector>

#include "shiba/net/heartbeat_server.hpp"
#include "shiba/net/http.hpp"

using namespace shiba::net;

namespace {

// Recorded from the extension: `POST /heartbeat` (Host port substituted).
std::string recordedHeartbeatRequest(int port) {
  return "POST /heartbeat HTTP/1.1\r\n"
         "Content-Type: application/json\r\n"
         "Content-Length: 108\r\n"
         "Host: 127.0.0.1:" +
         std::to_string(port) +
         "\r\n"
         "Connection: keep-alive\r\n"
         "\r\n"
         R"({"filePath":"/Users/dev/proj/src/main.ts","fileName":"main.ts","projectName":"proj","language":"typescript"})";
}

// Recorded from the extension: the status-bar poll.
std::string recordedStatsRequest(int port) {
  return "GET /stats/last24h HTTP/1.1\r\n"
         "Host: 127.0.0.1:" +
         std::to_string(port) +
         "\r\n"
         "Connection: keep-alive\r\n"
         "\r\n";
}

std::string closeRequest(const std::string& method, const std::string& target, const std::string* body = nullptr) {
  std::string r = method + " " + target + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n";
  if (body) r += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body->size()) + "\r\n";
  r += "\r\n";
  if (body) r += *body;
  return r;
}

struct Parsed {
  std::string statusLine;
  std::vector<std::pair<std::string, std::string>> headers;  // lower-cased names
  std::string body;
  std::string header(const std::string& n) const {
    for (const auto& [k, v] : headers)
      if (k == n) return v;
    return {};
  }
  bool has(const std::string& n) const {
    for (const auto& [k, v] : headers)
      if (k == n) return true;
    return false;
  }
};

Parsed parse(const std::string& raw) {
  Parsed p;
  auto end = raw.find("\r\n\r\n");
  REQUIRE(end != std::string::npos);
  std::string head = raw.substr(0, end);
  size_t pos = head.find("\r\n");
  p.statusLine = head.substr(0, pos);
  while (pos != std::string::npos && pos < head.size()) {
    size_t next = head.find("\r\n", pos + 2);
    std::string line = head.substr(pos + 2, next == std::string::npos ? std::string::npos : next - pos - 2);
    auto colon = line.find(':');
    if (colon != std::string::npos) {
      std::string k = line.substr(0, colon);
      for (char& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      std::string v = line.substr(colon + 1);
      while (!v.empty() && v.front() == ' ') v.erase(v.begin());
      p.headers.emplace_back(k, v);
    }
    pos = next;
  }
  std::string body = raw.substr(end + 4);
  if (p.header("transfer-encoding") == "chunked") {
    std::string decoded;
    size_t i = 0;
    while (i < body.size()) {
      size_t le = body.find("\r\n", i);
      size_t n = std::stoul(body.substr(i, le - i), nullptr, 16);
      if (n == 0) break;
      decoded += body.substr(le + 2, n);
      i = le + 2 + n + 2;
    }
    body = decoded;
  }
  p.body = body;
  return p;
}

struct Recorder {
  std::mutex m;
  std::vector<Heartbeat> got;
  HeartbeatHandlers handlers() {
    HeartbeatHandlers h;
    h.onHeartbeat = [this](const Heartbeat& hb) {
      std::lock_guard<std::mutex> lock(m);
      got.push_back(hb);
    };
    h.last24hMs = [] { return int64_t{1234567}; };
    return h;
  }
};

}  // namespace

TEST_CASE("heartbeat server: the extension's exact requests over a socket") {
  Recorder rec;
  HeartbeatServer server(rec.handlers());
  REQUIRE(server.start(0));  // never 51820 in tests
  REQUIRE(server.port() > 0);
  CHECK(server.port() != kDefaultCodeTrackerPort);

  auto raw = rawHttpExchange("127.0.0.1", server.port(), recordedHeartbeatRequest(server.port()));
  REQUIRE(raw);
  Parsed hb = parse(*raw);
  CHECK(hb.statusLine == "HTTP/1.1 204 No Content");
  CHECK(hb.body.empty());
  CHECK_FALSE(hb.has("content-type"));
  CHECK_FALSE(hb.has("access-control-allow-origin"));  // the TS sends no CORS headers
  {
    std::lock_guard<std::mutex> lock(rec.m);
    REQUIRE(rec.got.size() == 1);
    CHECK(rec.got[0].filePath == "/Users/dev/proj/src/main.ts");
    CHECK(rec.got[0].fileName == "main.ts");
    CHECK(rec.got[0].projectName.value_or("") == "proj");
    CHECK(rec.got[0].language == "typescript");
  }

  raw = rawHttpExchange("127.0.0.1", server.port(), recordedStatsRequest(server.port()));
  REQUIRE(raw);
  Parsed stats = parse(*raw);
  CHECK(stats.statusLine == "HTTP/1.1 200 OK");
  CHECK(stats.header("content-type") == "application/json");
  CHECK(stats.body == R"({"totalMs":1234567})");
  CHECK_FALSE(stats.has("access-control-allow-origin"));

  // Remaining recorded Node responses, over the socket.
  struct Case {
    std::string method, target;
    std::optional<std::string> body;
    std::string status, contentType, expectBody;
  };
  const std::vector<Case> cases = {
      {"GET", "/ping", std::nullopt, "HTTP/1.1 200 OK", "application/json", R"({"ok":true})"},
      {"GET", "/ping?x=1", std::nullopt, "HTTP/1.1 404 Not Found", "", ""},
      {"GET", "/heartbeat", std::nullopt, "HTTP/1.1 404 Not Found", "", ""},
      {"GET", "/nope", std::nullopt, "HTTP/1.1 404 Not Found", "", ""},
      {"OPTIONS", "/heartbeat", std::nullopt, "HTTP/1.1 404 Not Found", "", ""},
      {"POST", "/heartbeat", std::string(R"({"filePath":"/a.ts"})"), "HTTP/1.1 400 Bad Request", "",
       "Missing filePath/language"},
      {"POST", "/heartbeat", std::string("not json"), "HTTP/1.1 400 Bad Request", "",
       R"(SyntaxError: Unexpected token 'o', "not json" is not valid JSON)"},
  };
  for (const auto& c : cases) {
    CAPTURE(c.method);
    CAPTURE(c.target);
    auto r = rawHttpExchange("127.0.0.1", server.port(), closeRequest(c.method, c.target, c.body ? &*c.body : nullptr));
    REQUIRE(r);
    Parsed p = parse(*r);
    CHECK(p.statusLine == c.status);
    CHECK(p.header("content-type") == c.contentType);
    CHECK(p.body == c.expectBody);
  }
  server.stop();
  CHECK_FALSE(server.running());
}

TEST_CASE("heartbeat server: response bodies match codeTracker.ts byte for byte") {
  Recorder rec;
  auto h = rec.handlers();
  struct Case {
    std::string method, target, body;
    int status;
    std::optional<std::string> contentType;
    std::string expectBody;
  };
  // Expected bodies recorded from Node 20 running codeTracker.ts's handleRequest.
  const std::vector<Case> cases = {
      {"POST", "/heartbeat",
       R"({"filePath":"/Users/dev/proj/src/main.ts","fileName":"main.ts","projectName":"proj","language":"typescript"})",
       204, std::nullopt, ""},
      {"POST", "/heartbeat", R"({"filePath":"C:\\code\\a.py","language":"python"})", 204, std::nullopt, ""},
      {"POST", "/heartbeat", R"({"filePath":"/a.ts"})", 400, std::nullopt, "Missing filePath/language"},
      {"POST", "/heartbeat", R"({"filePath":"/a.ts","language":""})", 400, std::nullopt, "Missing filePath/language"},
      {"POST", "/heartbeat", "not json", 400, std::nullopt, R"(SyntaxError: Unexpected token 'o', "not json" is not valid JSON)"},
      {"POST", "/heartbeat", "", 400, std::nullopt, "SyntaxError: Unexpected end of JSON input"},
      {"POST", "/heartbeat", "null", 400, std::nullopt, "TypeError: Cannot read properties of null (reading 'filePath')"},
      {"GET", "/ping", "", 200, std::string("application/json"), R"({"ok":true})"},
      {"GET", "/stats/last24h", "", 200, std::string("application/json"), R"({"totalMs":1234567})"},
      {"GET", "/ping?x=1", "", 404, std::nullopt, ""},
      {"GET", "/heartbeat", "", 404, std::nullopt, ""},
      {"GET", "/nope", "", 404, std::nullopt, ""},
      {"OPTIONS", "/heartbeat", "", 404, std::nullopt, ""},
      {"HEAD", "/ping", "", 404, std::nullopt, ""},
      // Further V8 JSON.parse texts (checked with node -e).
      {"POST", "/heartbeat", R"({"a":1} x)", 400, std::nullopt,
       "SyntaxError: Unexpected non-whitespace character after JSON at position 8"},
      {"POST", "/heartbeat", R"({"a":)", 400, std::nullopt, "SyntaxError: Unexpected end of JSON input"},
      {"POST", "/heartbeat", "abcdefghijklmnopqrstu", 400, std::nullopt,
       R"(SyntaxError: Unexpected token 'a', "abcdefghij"... is not valid JSON)"},
      {"POST", "/heartbeat", R"({"filePath":"/a/b/c/d.ts","language": nope})", 400, std::nullopt,
       R"(SyntaxError: Unexpected token 'o', ..."nguage": nope}" is not valid JSON)"},
  };
  for (const auto& c : cases) {
    CAPTURE(c.method);
    CAPTURE(c.target);
    CAPTURE(c.body);
    HeartbeatHttpResponse r = handleHeartbeatRequest(c.method, c.target, c.body, h);
    CHECK(r.status == c.status);
    CHECK(r.contentType == c.contentType);
    CHECK(r.body == c.expectBody);
  }
  // What the handler received, as recorded from Node (`got`).
  REQUIRE(rec.got.size() == 2);
  CHECK(rec.got[1].filePath == "C:\\code\\a.py");
  CHECK(rec.got[1].fileName == "a.py");
  CHECK_FALSE(rec.got[1].projectName);
  CHECK(rec.got[1].language == "python");
}

TEST_CASE("heartbeat server: a taken port fails cleanly") {
  Recorder rec;
  HeartbeatServer a(rec.handlers());
  REQUIRE(a.start(0));
  HeartbeatServer b(rec.handlers());
  CHECK_FALSE(b.start(a.port()));
  CHECK_FALSE(b.running());
}
