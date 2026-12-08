#include <doctest/doctest.h>

#include <atomic>
#include <chrono>

#include "mock_server.hpp"
#include "net_test_util.hpp"
#include "shiba/net/auth_session.hpp"

using namespace shiba::net;
using namespace shiba::test;

namespace {

struct Harness {
  MockServer server;
  FakeClock clock;
  std::shared_ptr<MemoryKeyValueStore> storage = std::make_shared<MemoryKeyValueStore>();
  std::shared_ptr<SupabaseClient> client;
  shiba::AuthState identity;
  std::atomic<int> completeLogins{0};
  std::atomic<int> guestSwitches{0};
  std::atomic<int> changes{0};
  std::string lastLoginUser;

  Harness() { client = makeClient(server, storage, clock); }

  AuthHooks hooks() {
    AuthHooks h;
    h.getAuthState = [this] { return identity; };
    h.completeLogin = [this](const AuthUser& u) {
      ++completeLogins;
      lastLoginUser = u.id;
      identity.mode = shiba::AuthMode::Account;
      identity.userId = u.id;
    };
    h.setGuestIdentity = [this](bool) { ++guestSwitches; };
    h.onChange = [this](const AuthSnapshot&) { ++changes; };
    return h;
  }
  AuthSessionOptions options(int64_t retryMs = 60'000) {
    AuthSessionOptions o;
    o.now = [this] { return clock(); };
    o.retryMs = retryMs;
    return o;
  }
  void accountMode(const std::string& id = "user-1") {
    identity.mode = shiba::AuthMode::Account;
    identity.userId = id;
  }
};

}  // namespace

TEST_CASE("session rules: temporary outage keeps the session, stays on the account, retries in 60 s") {
  for (int status : {500, 503, 522}) {
    CAPTURE(status);
    Harness h;
    h.accountMode();
    storeSession(*h.storage, *h.client, "a", "r", h.clock() / 1000 - 10);
    h.server.reply("POST", "/auth/v1/token", status, "");
    AuthSessionManager mgr(h.client, h.hooks(), h.options());

    const int64_t before = h.clock();
    AuthSnapshot s = mgr.resolve();
    CHECK(s.status == AuthStatus::Authenticated);
    CHECK(s.reconnecting);
    REQUIRE(s.nextRetryAt);
    CHECK(*s.nextRetryAt == h.clock() + 60'000);
    CHECK(*s.nextRetryAt >= before + 60'000);
    CHECK(h.storage->getItem(h.client->storageKey()));  // session kept
    CHECK(h.completeLogins == 0);
    CHECK(h.guestSwitches == 0);  // never moves to the guest folder
    CHECK(h.identity.mode == shiba::AuthMode::Account);

    // Supabase comes back: the next retry restores the session in place.
    h.clock.advance(61'000);
    h.server.on("POST", "/auth/v1/token", [](const httplib::Request&, httplib::Response& res) {
      res.set_content(sessionResponse("new", "r2", 3600).dump(), "application/json");
    });
    s = mgr.resolve();
    CHECK(s.status == AuthStatus::Authenticated);
    CHECK_FALSE(s.reconnecting);
    CHECK_FALSE(s.nextRetryAt);
    REQUIRE(s.user);
    CHECK(s.user->id == "user-1");
    CHECK(h.completeLogins == 0);  // identity matched: no reconcile, no restore
  }
}

TEST_CASE("session rules: network down is treated like an outage") {
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  SupabaseOptions opts;
  opts.now = [&] { return clock(); };
  opts.sleep = [&](int64_t ms) { clock.advance(ms); };
  SupabaseConfig cfg{"http://127.0.0.1:" + std::to_string(closedPort()), "anon-key", "sb-test-auth-token"};
  auto client = std::make_shared<SupabaseClient>(cfg, std::make_shared<HttpClient>(), storage, opts);
  storeSession(*storage, *client, "a", "r", clock() / 1000 - 10);
  shiba::AuthState identity{shiba::AuthMode::Account, std::string("user-1"), false, std::nullopt};
  int guest = 0;
  AuthHooks hooks;
  hooks.getAuthState = [&] { return identity; };
  hooks.setGuestIdentity = [&](bool) { ++guest; };
  AuthSessionOptions o;
  o.now = [&] { return clock(); };
  AuthSessionManager mgr(client, hooks, o);
  AuthSnapshot s = mgr.resolve();
  CHECK(s.status == AuthStatus::Authenticated);
  CHECK(s.reconnecting);
  CHECK(storage->getItem("sb-test-auth-token"));
  CHECK(guest == 0);
}

TEST_CASE("session rules: a rejected session asks to sign in but keeps the account's data folder") {
  Harness h;
  h.accountMode();
  storeSession(*h.storage, *h.client, "a", "r", h.clock() / 1000 - 10);
  h.server.reply("POST", "/auth/v1/token", 400, R"({"error":"invalid_grant","error_description":"Invalid Refresh Token"})");
  AuthSessionManager mgr(h.client, h.hooks(), h.options());
  AuthSnapshot s = mgr.resolve();
  CHECK(s.status == AuthStatus::NeedsAuth);
  CHECK_FALSE(s.reconnecting);
  CHECK_FALSE(h.storage->getItem(h.client->storageKey()));  // session cleared
  CHECK(h.guestSwitches == 0);                               // data folder untouched
  CHECK(h.identity.mode == shiba::AuthMode::Account);
}

TEST_CASE("session rules: guest and first-login paths") {
  SUBCASE("guest who skipped login") {
    Harness h;
    h.identity.skipLogin = true;
    AuthSessionManager mgr(h.client, h.hooks(), h.options());
    CHECK(mgr.resolve().status == AuthStatus::Guest);
  }
  SUBCASE("guest who never chose") {
    Harness h;
    AuthSessionManager mgr(h.client, h.hooks(), h.options());
    CHECK(mgr.resolve().status == AuthStatus::NeedsAuth);
  }
  SUBCASE("a guest during an outage is not marked reconnecting") {
    Harness h;
    h.identity.skipLogin = true;
    storeSession(*h.storage, *h.client, "a", "r", h.clock() / 1000 - 10);
    h.server.reply("POST", "/auth/v1/token", 503, "");
    AuthSessionManager mgr(h.client, h.hooks(), h.options());
    AuthSnapshot s = mgr.resolve();
    CHECK(s.status == AuthStatus::Guest);
    CHECK_FALSE(s.reconnecting);
  }
  SUBCASE("a session whose identity folder is not active runs the full login") {
    Harness h;
    storeSession(*h.storage, *h.client, "a", "r", h.clock() / 1000 + 3600, "user-9");
    AuthSessionManager mgr(h.client, h.hooks(), h.options());
    AuthSnapshot s = mgr.resolve();
    CHECK(h.completeLogins == 1);
    CHECK(h.lastLoginUser == "user-9");
    CHECK(s.status == AuthStatus::Authenticated);
  }
}

TEST_CASE("session rules: the background thread retries until Supabase answers") {
  Harness h;
  h.accountMode();
  storeSession(*h.storage, *h.client, "a", "r", h.clock() / 1000 - 10);
  std::atomic<int> calls{0};
  h.server.on("POST", "/auth/v1/token", [&](const httplib::Request&, httplib::Response& res) {
    if (++calls <= 8) {  // the first resolve: 8 backoff attempts, all 522
      res.status = 522;
      return;
    }
    res.set_content(sessionResponse("new", "r2", 3600).dump(), "application/json");
  });
  AuthSessionManager mgr(h.client, h.hooks(), h.options(50));
  mgr.start();
  // Advance the fake clock past the refresh-failure cooldown so the retry hits the server.
  for (int i = 0; i < 200 && (mgr.snapshot().reconnecting || mgr.snapshot().status == AuthStatus::Loading ||
                              !mgr.snapshot().user); ++i) {
    h.clock.advance(61'000);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  mgr.stop();
  AuthSnapshot s = mgr.snapshot();
  CHECK_FALSE(s.reconnecting);
  CHECK(s.status == AuthStatus::Authenticated);
  CHECK(calls >= 9);
}

TEST_CASE("session rules: deep link completes the OAuth sign-in; sign-out is the only path to guest") {
  Harness h;
  AuthSessionManager mgr(h.client, h.hooks(), h.options());
  h.client->getOAuthSignInUrl("google");
  h.server.on("POST", "/auth/v1/token", [](const httplib::Request&, httplib::Response& res) {
    res.set_content(sessionResponse("acc", "ref", 3600).dump(), "application/json");
  });
  mgr.handleDeepLink("shibatrack://auth-callback?code=xyz");
  CHECK(h.completeLogins == 1);
  CHECK(mgr.snapshot().status == AuthStatus::Authenticated);
  CHECK(h.server.requests("/auth/v1/token")[0].param("grant_type") == "pkce");

  mgr.openSignIn();
  CHECK(mgr.snapshot().status == AuthStatus::NeedsAuth);
  CHECK(mgr.snapshot().signInOpen);
  mgr.closeSignIn();
  CHECK(mgr.snapshot().status == AuthStatus::Authenticated);

  h.server.reply("POST", "/auth/v1/logout", 204, "");
  mgr.signOut();
  CHECK(h.guestSwitches == 1);
  CHECK(mgr.snapshot().status == AuthStatus::NeedsAuth);
  CHECK_FALSE(h.storage->getItem(h.client->storageKey()));
}

TEST_CASE("session rules: a failed code exchange reports authError") {
  Harness h;
  AuthSessionManager mgr(h.client, h.hooks(), h.options());
  mgr.handleDeepLink("shibatrack://auth-callback?code=xyz");  // no verifier stored
  CHECK(mgr.snapshot().authError.has_value());
  CHECK(h.completeLogins == 0);
  mgr.handleDeepLink("shibatrack://auth-callback?nothing=1");  // ignored
}
