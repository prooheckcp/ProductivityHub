#include <doctest/doctest.h>

#include <chrono>
#include <condition_variable>
#include <future>

#include "mock_server.hpp"
#include "shiba/net/encoding.hpp"
#include "shiba/net/http.hpp"

using namespace shiba::net;
using shiba::test::MockServer;

TEST_CASE("http: GET/POST/PATCH/DELETE carry method, headers and body") {
  MockServer server;
  server.on("GET", "/thing", [](const httplib::Request& req, httplib::Response& res) {
    res.set_header("X-Echo", req.get_header_value("X-Custom"));
    res.set_content(R"({"ok":true})", "application/json");
  });
  server.reply("POST", "/thing", 201, R"({"id":1})");
  server.reply("PATCH", "/thing", 200, "{}");
  server.reply("DELETE", "/thing", 204, "");

  HttpClient http;
  HttpRequest get(HttpMethod::Get, server.url() + "/thing?x=1");
  get.header("X-Custom", "hello");
  HttpResponse r = http.send(get);
  CHECK(r.ok());
  CHECK(r.status == 200);
  CHECK(r.header("x-echo").value_or("") == "hello");
  REQUIRE(r.json());
  CHECK((*r.json())["ok"] == true);

  HttpRequest post(HttpMethod::Post, server.url() + "/thing");
  post.json({{"a", 1}});
  r = http.send(post);
  CHECK(r.status == 201);

  HttpRequest patch(HttpMethod::Patch, server.url() + "/thing");
  patch.json({{"b", "two"}});
  CHECK(http.send(patch).status == 200);
  CHECK(http.send(HttpRequest(HttpMethod::Delete, server.url() + "/thing")).status == 204);

  auto log = server.requests("/thing");
  REQUIRE(log.size() == 4);
  CHECK(log[0].method == "GET");
  CHECK(log[0].target == "/thing?x=1");
  CHECK(log[1].method == "POST");
  CHECK(log[1].body == R"({"a":1})");
  CHECK(log[1].header("Content-Type") == "application/json");
  CHECK(log[2].method == "PATCH");
  CHECK(log[2].body == R"({"b":"two"})");
  CHECK(log[3].method == "DELETE");
}

TEST_CASE("http: binary upload arrives byte for byte") {
  MockServer server;
  server.reply("POST", "/upload", 200, "{}");
  std::string bytes;
  for (int i = 0; i < 70000; ++i) bytes.push_back(static_cast<char>(i * 31 % 256));
  HttpClient http;
  HttpRequest req(HttpMethod::Post, server.url() + "/upload");
  req.header("Content-Type", "image/png");
  req.body = bytes;
  CHECK(http.send(req).ok());
  auto log = server.requests("/upload");
  REQUIRE(log.size() == 1);
  CHECK(log[0].body == bytes);
  CHECK(log[0].header("Content-Type") == "image/png");
}

TEST_CASE("http: timeout and connection refused come back as errors, never throw") {
  MockServer server;
  server.on("GET", "/slow", [](const httplib::Request&, httplib::Response& res) {
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    res.set_content("late", "text/plain");
  });
  HttpClient http;
  HttpRequest slow(HttpMethod::Get, server.url() + "/slow");
  slow.timeoutMs = 100;
  HttpResponse r = http.send(slow);
  CHECK(r.status == 0);
  CHECK(r.networkError());
  CHECK_FALSE(r.error.empty());

  HttpResponse refused = http.send(HttpRequest(HttpMethod::Get, "http://127.0.0.1:" + std::to_string(shiba::test::closedPort()) + "/"));
  CHECK(refused.status == 0);
  CHECK(refused.networkError());
  CHECK_FALSE(refused.error.empty());
}

TEST_CASE("http: sendAsync runs on a worker thread") {
  MockServer server;
  server.reply("GET", "/a", 200, R"({"n":7})");
  HttpClient http(2);
  std::promise<HttpResponse> done;
  auto fut = done.get_future();
  http.sendAsync(HttpRequest(HttpMethod::Get, server.url() + "/a"), [&](HttpResponse r) { done.set_value(std::move(r)); });
  REQUIRE(fut.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  HttpResponse r = fut.get();
  CHECK(r.status == 200);
  CHECK((*r.json())["n"] == 7);
}

TEST_CASE("encoding: URL encoders, base64url and SHA-256") {
  CHECK(encodeURIComponent("shibatrack://auth-callback") == "shibatrack%3A%2F%2Fauth-callback");
  CHECK(encodeURIComponent("a b~*'()!") == "a%20b~*'()!");
  CHECK(formEncode("a b,c\"d") == "a+b%2Cc%22d");
  CHECK(formEncode({{"x", "1"}, {"y", "a/b"}}) == "x=1&y=a%2Fb");
  std::string v;
  CHECK(queryParam("shibatrack://auth-callback?code=abc%2Bd&x=1", "code", v));
  CHECK(v == "abc+d");
  CHECK_FALSE(queryParam("http://h/?a=1", "code", v));
  // RFC 7636 appendix B.
  CHECK(base64UrlEncode(sha256Bytes("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")) ==
        "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
  CHECK(base64Encode("") == "");
  CHECK(base64Encode("f") == "Zg==");
  CHECK(base64Encode("fo") == "Zm8=");
  CHECK(base64Encode("foo") == "Zm9v");
  // Two-block message.
  auto d = sha256(std::string(1000, 'a'));
  CHECK(d[0] == 0x41);
  CHECK(d[1] == 0xed);
  CHECK(randomBytes(48).size() == 48);
}
