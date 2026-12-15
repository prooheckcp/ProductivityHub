#include <doctest/doctest.h>

#include "mock_server.hpp"
#include "net_test_util.hpp"
#include "shiba/net/encoding.hpp"
#include "shiba/net/supabase.hpp"

using namespace shiba::net;
using namespace shiba::test;

TEST_CASE("auth: refresh success replaces the stored session") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  storeSession(*storage, *client, "old-access", "old-refresh", clock() / 1000 - 10);  // expired
  server.on("POST", "/auth/v1/token", [&](const httplib::Request& req, httplib::Response& res) {
    res.set_content(sessionResponse("new-access", "new-refresh", 3600).dump(), "application/json");
  });

  SessionResult r = client->getSession();
  REQUIRE(r.session);
  CHECK_FALSE(r.error);
  CHECK(r.session->accessToken == "new-access");
  CHECK(r.session->user.id == "user-1");
  CHECK(r.session->expiresAt == clock() / 1000 + 3600);

  auto log = server.requests("/auth/v1/token");
  REQUIRE(log.size() == 1);
  CHECK(log[0].param("grant_type") == "refresh_token");
  CHECK(nlohmann::json::parse(log[0].body) == nlohmann::json{{"refresh_token", "old-refresh"}});
  CHECK(log[0].header("apikey") == "anon-key");
  CHECK(log[0].header("Authorization") == "Bearer anon-key");
  CHECK(log[0].header("X-Supabase-Api-Version") == "2024-01-01");
  CHECK(log[0].header("Content-Type") == "application/json;charset=UTF-8");

  auto stored = nlohmann::json::parse(*storage->getItem(client->storageKey()));
  CHECK(stored["access_token"] == "new-access");
  CHECK(stored["refresh_token"] == "new-refresh");
  CHECK(stored["expires_at"] == clock() / 1000 + 3600);

  // Fresh now: no second request.
  CHECK(client->getSession().session->accessToken == "new-access");
  CHECK(server.count("/auth/v1/token") == 1);
}

TEST_CASE("auth: invalid_grant / 401 clears the session (non-retryable)") {
  for (int status : {400, 401}) {
    CAPTURE(status);
    MockServer server;
    FakeClock clock;
    auto storage = std::make_shared<MemoryKeyValueStore>();
    auto client = makeClient(server, storage, clock);
    storeSession(*storage, *client, "a", "r", clock() / 1000 - 10);
    server.reply("POST", "/auth/v1/token", status,
                 R"({"error":"invalid_grant","error_description":"Invalid Refresh Token: Refresh Token Not Found"})");
    SessionResult r = client->getSession();
    CHECK_FALSE(r.session);
    REQUIRE(r.error);
    CHECK(r.error->kind == AuthErrorKind::Api);
    CHECK_FALSE(r.error->retryable());
    CHECK(r.error->status == status);
    CHECK(r.error->code == "invalid_grant");
    CHECK(r.error->message == "Invalid Refresh Token: Refresh Token Not Found");
    CHECK_FALSE(storage->getItem(client->storageKey()));
    CHECK(server.count("/auth/v1/token") == 1);  // not retried
  }
}

TEST_CASE("auth: new-style error code from the 2024-01-01 API") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  storeSession(*storage, *client, "a", "r", clock() / 1000 - 10);
  server.on("POST", "/auth/v1/token", [](const httplib::Request&, httplib::Response& res) {
    res.status = 400;
    res.set_header("X-Supabase-Api-Version", "2024-01-01");
    res.set_content(R"({"code":"refresh_token_not_found","msg":"Invalid Refresh Token: Refresh Token Not Found"})",
                    "application/json");
  });
  SessionResult r = client->getSession();
  REQUIRE(r.error);
  CHECK(r.error->code == "refresh_token_not_found");
  CHECK_FALSE(storage->getItem(client->storageKey()));
}

TEST_CASE("auth: 500 / 503 / 522 keep the session and report a retryable error") {
  for (int status : {500, 503, 522}) {
    CAPTURE(status);
    MockServer server;
    FakeClock clock;
    auto storage = std::make_shared<MemoryKeyValueStore>();
    SupabaseOptions opts;
    opts.now = [&] { return clock(); };
    opts.sleep = [&](int64_t ms) { clock.advance(ms); };
    auto client = makeClient(server, storage, clock, opts);
    storeSession(*storage, *client, "a", "r", clock() / 1000 - 10);
    const std::string before = *storage->getItem(client->storageKey());
    server.reply("POST", "/auth/v1/token", status, status == 522 ? "" : R"({"message":"upstream"})",
                 status == 522 ? "text/html" : "application/json");

    SessionResult r = client->getSession();
    CHECK_FALSE(r.session);
    REQUIRE(r.error);
    CHECK(r.error->retryable());
    CHECK(r.error->kind == AuthErrorKind::RetryableFetch);
    CHECK(r.error->status == status);
    CHECK(storage->getItem(client->storageKey()).value_or("") == before);
    // auth-js backoff inside one 30 s tick: 200, 400, ... 12800 ms -> 8 attempts.
    CHECK(server.count("/auth/v1/token") == 8);

    // Within the 60 s failure cooldown the same refresh token is not retried.
    CHECK(client->getSession().error->retryable());
    CHECK(server.count("/auth/v1/token") == 8);
    clock.advance(61'000);
    client->getSession();
    CHECK(server.count("/auth/v1/token") == 16);
  }
}

TEST_CASE("auth: network down keeps the session") {
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  SupabaseOptions opts;
  opts.now = [&] { return clock(); };
  opts.sleep = [&](int64_t ms) { clock.advance(ms); };
  SupabaseConfig cfg{"http://127.0.0.1:" + std::to_string(closedPort()), "anon-key", "sb-test-auth-token"};
  auto client = std::make_shared<SupabaseClient>(cfg, std::make_shared<HttpClient>(), storage, opts);
  storeSession(*storage, *client, "a", "r", clock() / 1000 - 10);
  SessionResult r = client->getSession();
  CHECK_FALSE(r.session);
  REQUIRE(r.error);
  CHECK(r.error->retryable());
  CHECK(r.error->status == 0);
  CHECK(storage->getItem("sb-test-auth-token"));
}

TEST_CASE("auth: a rejected proactive refresh keeps a still-valid access token") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  storeSession(*storage, *client, "still-good", "r", clock() / 1000 + 60);  // inside the 90 s margin
  server.reply("POST", "/auth/v1/token", 400, R"({"error":"invalid_grant","error_description":"nope"})");
  SessionResult r = client->getSession();
  REQUIRE(r.session);
  CHECK(r.session->accessToken == "still-good");
  CHECK(storage->getItem(client->storageKey()));
}

TEST_CASE("auth: storage key and OAuth URL match supabase-js") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  SupabaseConfig cfg{"https://abcdefgh.supabase.co/", "anon", ""};
  SupabaseClient c(cfg, std::make_shared<HttpClient>(), storage);
  CHECK(c.storageKey() == "sb-abcdefgh-auth-token");

  auto client = makeClient(server, storage, clock);
  std::string url = client->getOAuthSignInUrl("google");
  std::string prefix = server.url() + "/auth/v1/authorize?provider=google&redirect_to=shibatrack%3A%2F%2Fauth-callback&code_challenge=";
  CHECK(url.substr(0, prefix.size()) == prefix);
  CHECK(url.find("&code_challenge_method=s256&skip_http_redirect=true") != std::string::npos);
  std::string challenge;
  REQUIRE(queryParam(url, "code_challenge", challenge));
  auto verifier = storage->getItem(client->storageKey() + "-code-verifier");
  REQUIRE(verifier);
  CHECK(verifier->size() == 112);
  CHECK(base64UrlEncode(sha256Bytes(*verifier)) == challenge);
}

TEST_CASE("auth: PKCE code exchange") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  client->getOAuthSignInUrl("google");
  const std::string verifier = *storage->getItem(client->storageKey() + "-code-verifier");
  server.on("POST", "/auth/v1/token", [](const httplib::Request&, httplib::Response& res) {
    res.set_content(sessionResponse("acc", "ref", 3600).dump(), "application/json");
  });
  SessionResult r = client->exchangeCodeForSession("the-code");
  REQUIRE(r.session);
  CHECK(r.session->user.id == "user-1");
  auto log = server.requests("/auth/v1/token");
  REQUIRE(log.size() == 1);
  CHECK(log[0].param("grant_type") == "pkce");
  CHECK(nlohmann::json::parse(log[0].body) == nlohmann::json{{"auth_code", "the-code"}, {"code_verifier", verifier}});
  CHECK_FALSE(storage->getItem(client->storageKey() + "-code-verifier"));
  CHECK(storage->getItem(client->storageKey()));

  // A second exchange has no verifier any more.
  SessionResult again = client->exchangeCodeForSession("x");
  REQUIRE(again.error);
  CHECK(again.error->kind == AuthErrorKind::PkceVerifierMissing);
}

TEST_CASE("auth: getUser and sign out") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  storeSession(*storage, *client, "acc", "ref", clock() / 1000 + 3600);
  server.reply("GET", "/auth/v1/user", 200, R"({"id":"user-1","email":"a@b.c"})");
  UserResult u = client->getUser();
  REQUIRE(u.user);
  CHECK(u.user->email.value_or("") == "a@b.c");
  CHECK(server.requests("/auth/v1/user")[0].header("Authorization") == "Bearer acc");

  // Sign-out always ends the local session, even when the server is down.
  server.reply("POST", "/auth/v1/logout", 503, "");
  client->signOut();
  auto log = server.requests("/auth/v1/logout");
  REQUIRE(log.size() == 1);
  CHECK(log[0].param("scope") == "global");
  CHECK(log[0].header("Authorization") == "Bearer acc");
  CHECK_FALSE(storage->getItem(client->storageKey()));
}

TEST_CASE("auth: password sign-in and sign-up bodies") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  server.on("POST", "/auth/v1/token", [](const httplib::Request&, httplib::Response& res) {
    res.set_content(sessionResponse("acc", "ref", 3600).dump(), "application/json");
  });
  SessionResult r = client->signInWithPassword("a@b.c", "pw");
  REQUIRE(r.session);
  auto log = server.requests("/auth/v1/token");
  CHECK(log[0].param("grant_type") == "password");
  CHECK(nlohmann::json::parse(log[0].body) ==
        nlohmann::json{{"email", "a@b.c"}, {"password", "pw"}, {"gotrue_meta_security", nlohmann::json::object()}});

  server.reply("POST", "/auth/v1/signup", 200, R"({"id":"u2","email":"x@y.z","identities":[]})");
  SignUpResult s = client->signUp("x@y.z", "pw");
  CHECK_FALSE(s.error);
  CHECK_FALSE(s.session);
  REQUIRE(s.user);
  CHECK(s.user->id == "u2");
  auto body = nlohmann::json::parse(server.requests("/auth/v1/signup")[0].body);
  CHECK(body["code_challenge_method"] == "s256");
  CHECK(body["email"] == "x@y.z");
}
