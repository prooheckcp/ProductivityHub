#include <doctest/doctest.h>

#include <atomic>
#include <future>

#include "mock_server.hpp"
#include "net_test_util.hpp"
#include "shiba/net/sync.hpp"

using namespace shiba::net;
using namespace shiba::test;

namespace {

constexpr int64_t kMin = 60 * 1000;
constexpr int64_t kHour = 60 * kMin;

struct SyncFixture {
  MockServer server;
  FakeClock clock;
  std::shared_ptr<MemoryKeyValueStore> sessionStore = std::make_shared<MemoryKeyValueStore>();
  std::shared_ptr<MemoryKeyValueStore> kv = std::make_shared<MemoryKeyValueStore>();
  std::shared_ptr<SupabaseClient> client;
  shiba::AuthState identity{shiba::AuthMode::Account, std::string("user-1"), false, std::nullopt};
  std::vector<CodingLeaderboardRow> coding{{"C++", 1000, 100, "2026-05-28", 500, "2026-W22"},
                                           {"Lua", 2000, 0, "2026-05-28", 0, "2026-W22"}};
  std::vector<AppLeaderboardRow> apps{{"devtools", "VS Code", 3000, 300, "2026-05-28", 900, "2026-W22"}};
  nlohmann::json bundle;
  std::atomic<int> bundleCalls{0};

  SyncFixture() {
    client = makeClient(server, sessionStore, clock);
    storeSession(*sessionStore, *client, "jwt", "r", clock() / 1000 + 100 * 3600);
    server.reply("POST", "/rest/v1/coding_leaderboard", 201, "");
    server.reply("POST", "/rest/v1/app_leaderboard", 201, "");
    server.reply("POST", "/rest/v1/user_data", 201, "");
    bundle = {{"exportedAt", 1},
              {"settings", {{"backgroundGradient", "indigo"}, {"font", "system"}, {"launchAtLogin", true},
                            {"showTimerOverlay", false}, {"language", nullptr}}},
              {"timers", nlohmann::json::array({{{"id", "t1"}}})},
              {"timerSessions", nlohmann::json::array({{{"id", "s1"}, {"durationMs", 1500}}})},
              {"appUsageSessions", nlohmann::json::array({{{"id", "a1"}, {"durationMs", 2500}}})},
              {"codingSessions", nlohmann::json::array()},
              {"achievements", {{"unlocked", {{"first-timer", 5}}}}}};
  }

  SyncDataSource source() {
    SyncDataSource s;
    s.authState = [this] { return identity; };
    s.codingLeaderboardRows = [this] { return coding; };
    s.appLeaderboardRows = [this] { return apps; };
    s.bundle = [this] {
      ++bundleCalls;
      return bundle;
    };
    return s;
  }
  PushEngineOptions options() {
    PushEngineOptions o;
    o.now = [this] { return clock(); };
    return o;
  }
  size_t leaderboardRequests() { return server.count("/rest/v1/coding_leaderboard") + server.count("/rest/v1/app_leaderboard"); }
  std::vector<RecordedRequest> backupPosts() {
    std::vector<RecordedRequest> out;
    for (const auto& r : server.requests("/rest/v1/user_data"))
      if (r.method == "POST") out.push_back(r);
    return out;
  }
  size_t backups() { return backupPosts().size(); }
};

}  // namespace

TEST_CASE("sync pacing: leaderboards every 5 minutes, per-row diffs, no backup within 6 hours") {
  SyncFixture f;
  writeLastBackupAt(*f.kv, "user-1", f.clock());  // backed up just now (persisted from an earlier run)
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());

  // Start: forced leaderboard flush, all rows.
  FlushReport r = engine.flush(true);
  CHECK(r.ran);
  CHECK(r.codingRowsSent == 2);
  CHECK(r.appRowsSent == 1);
  CHECK_FALSE(r.backupDue);
  CHECK(f.backups() == 0);
  CHECK(f.bundleCalls == 0);  // the snapshot is not even built

  // Every 60 s tick for the next 5 minutes: nothing due, nothing sent.
  for (int i = 1; i < 5; ++i) {
    f.clock.advance(kMin);
    r = engine.flush(false);
    CHECK_FALSE(r.ran);
  }
  CHECK(f.leaderboardRequests() == 2);

  // At 5 minutes leaderboards are due but nothing changed: no request at all.
  f.clock.advance(kMin);
  r = engine.flush(false);
  CHECK(r.leaderboardsDue);
  CHECK(r.codingRowsSent == 0);
  CHECK(r.appRowsSent == 0);
  CHECK(f.leaderboardRequests() == 2);

  // One row changes: only that row goes up, at the next 5-minute mark.
  f.coding[0].todayMs = 160;
  f.clock.advance(kMin);
  CHECK_FALSE(engine.flush(false).leaderboardsDue);
  f.clock.advance(4 * kMin);
  r = engine.flush(false);
  CHECK(r.codingRowsSent == 1);
  CHECK(r.appRowsSent == 0);
  auto coding = f.server.requests("/rest/v1/coding_leaderboard");
  REQUIRE(coding.size() == 2);
  auto body = nlohmann::json::parse(coding[1].body);
  REQUIRE(body.size() == 1);
  CHECK(body[0]["language"] == "C++");
  CHECK(body[0]["today_ms"] == 160);

  // A whole day of ticks just under the 6 h mark: still no backup.
  while (f.clock() < readLastBackupAt(*f.kv, "user-1") + 6 * kHour - kMin) {
    f.clock.advance(kMin);
    engine.flush(false);
  }
  CHECK(f.backups() == 0);
  CHECK(f.bundleCalls == 0);

  // At 6 h the snapshot goes up once, with machine-only settings stripped.
  f.clock.advance(kMin);
  r = engine.flush(false);
  CHECK(r.backupDue);
  CHECK(r.backupUploaded);
  REQUIRE(f.backups() == 1);
  auto up = f.backupPosts().at(0);
  CHECK(up.param("on_conflict") == "user_id");
  auto row = nlohmann::json::parse(up.body);
  CHECK(row["user_id"] == "user-1");
  CHECK(row["total_tracked_ms"] == 4000);
  CHECK(row["bundle"]["settings"] == nlohmann::json{{"backgroundGradient", "indigo"}, {"font", "system"}, {"language", nullptr}});
  CHECK(row["bundle"]["timers"].size() == 1);
  CHECK(readLastBackupAt(*f.kv, "user-1") == f.clock());  // persisted
  CHECK(f.kv->getItem("sync:last-backup-at:user-1").value_or("") == std::to_string(f.clock()));
}

TEST_CASE("sync pacing: an unchanged snapshot is not re-uploaded") {
  SyncFixture f;
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  FlushReport r = engine.flush(true);  // never backed up: due immediately
  CHECK(r.backupUploaded);
  CHECK(f.backups() == 1);
  f.clock.advance(7 * kHour);
  r = engine.flush(false);
  CHECK(r.backupDue);
  CHECK_FALSE(r.backupUploaded);  // same signature
  CHECK(f.backups() == 1);
  f.bundle["timerSessions"].push_back({{"id", "s2"}, {"durationMs", 10}});
  // The comparison exports everything, so it runs every 15 minutes, not every tick.
  f.clock.advance(14 * kMin);
  CHECK_FALSE(engine.flush(false).backupDue);
  f.clock.advance(kMin);
  CHECK(engine.flush(false).backupUploaded);
  CHECK(f.backups() == 2);
}

TEST_CASE("sync: hiding the window flushes leaderboards early, never the snapshot") {
  SyncFixture f;
  writeLastBackupAt(*f.kv, "user-1", f.clock());
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  engine.flush(true);
  f.coding[1].allTimeMs = 2100;
  f.clock.advance(30 * 1000);
  engine.onWindowHidden();  // not started: flushes inline
  CHECK(f.server.count("/rest/v1/coding_leaderboard") == 2);
  CHECK(f.backups() == 0);
  engine.onQuit();
  CHECK(f.backups() == 0);
}

TEST_CASE("sync: never pushes under another identity") {
  SyncFixture f;
  f.identity.userId = "someone-else";
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  FlushReport r = engine.flush(true);
  CHECK_FALSE(r.ran);
  CHECK(f.server.requests().empty());
  f.identity = shiba::AuthState{};  // signed out to guest
  CHECK_FALSE(engine.flush(true).ran);
  CHECK(f.server.requests().empty());
}

TEST_CASE("sync: busy guard skips a flush while another runs; failures retry later") {
  SyncFixture f;
  std::promise<void> entered, release;
  auto releaseFuture = release.get_future().share();
  std::atomic<bool> first{true};
  f.server.on("POST", "/rest/v1/user_data", [&](const httplib::Request&, httplib::Response& res) {
    if (first.exchange(false)) {
      entered.set_value();
      releaseFuture.wait();
    }
    res.status = 201;
  });
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  auto running = std::async(std::launch::async, [&] { return engine.flush(true); });
  entered.get_future().wait();
  CHECK_FALSE(engine.flush(true).ran);  // busy
  release.set_value();
  CHECK(running.get().backupUploaded);

  // Leaderboard failure: retried on the next tick even inside the 5-minute window.
  SyncFixture g;
  writeLastBackupAt(*g.kv, "user-1", g.clock());
  g.server.reply("POST", "/rest/v1/coding_leaderboard", 503, R"({"message":"unavailable"})");
  PushEngine e2(g.client, "user-1", g.source(), g.kv, g.options());
  FlushReport r = e2.flush(true);
  CHECK(r.error.value_or("") == "unavailable");
  g.server.reply("POST", "/rest/v1/coding_leaderboard", 201, "");
  g.clock.advance(kMin);
  r = e2.flush(false);
  CHECK(r.leaderboardsDue);
  CHECK(r.codingRowsSent == 2);
  CHECK(r.appRowsSent == 0);  // the app rows went up the first time
}

TEST_CASE("sync: the engine thread flushes on start and on hide") {
  SyncFixture f;
  writeLastBackupAt(*f.kv, "user-1", f.clock());
  PushEngineOptions o = f.options();
  o.tickMs = 20;
  PushEngine engine(f.client, "user-1", f.source(), f.kv, o);
  engine.start();
  for (int i = 0; i < 200 && f.leaderboardRequests() < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(f.leaderboardRequests() == 2);
  f.coding[0].allTimeMs = 9999;
  engine.onWindowHidden();
  for (int i = 0; i < 200 && f.leaderboardRequests() < 3; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  engine.stop();
  CHECK(f.leaderboardRequests() == 3);
  CHECK(f.backups() == 0);
}

TEST_CASE("bundle helpers") {
  CHECK_FALSE(bundleHasData(nlohmann::json::object()));
  CHECK_FALSE(bundleHasData({{"timers", nlohmann::json::array()}, {"settings", {{"font", "serif"}}}}));
  CHECK(bundleHasData({{"countdownTimers", {{{"id", "c"}}}}}));
  CHECK(computeTotalTrackedMs({{"codingSessions", {{{"durationMs", 5}}, {{"durationMs", 7}}}}}) == 12);
  CHECK(pickSyncedSettings({{"font", "mono"}, {"launchAtLogin", true}}) == nlohmann::json{{"font", "mono"}});
}

TEST_CASE("login reconcile: local-first, restore on a fresh machine, guest adoption asked once") {
  auto run = [](SyncFixture& f, shiba::AuthState before, nlohmann::json guestBundle, nlohmann::json accountBundle,
                std::optional<bool> answer, int* asked, nlohmann::json* restored, std::vector<std::string>* claimed) {
    shiba::AuthState state = before;
    LoginHooks hooks;
    hooks.getAuthState = [&] { return state; };
    hooks.getBundle = [&]() -> nlohmann::json {
      return state.mode == shiba::AuthMode::Guest ? guestBundle : accountBundle;
    };
    hooks.setAccountIdentity = [&](const std::string& id) {
      state.mode = shiba::AuthMode::Account;
      state.userId = id;
    };
    hooks.restoreBundle = [&](const nlohmann::json& b) {
      *restored = b;
      accountBundle = b;
    };
    hooks.claimGuestData = [&](const std::string& id) { claimed->push_back(id); };
    hooks.askUpload = [&] {
      ++*asked;
      return answer.value_or(false);
    };
    return completeLogin(*f.client, *f.kv, "user-1", hooks, [&] { return f.clock(); });
  };
  const nlohmann::json data = {{"timers", {{{"id", "t"}}}}};
  const nlohmann::json empty = nlohmann::json::object();
  shiba::AuthState guest{};
  shiba::AuthState claimedGuest{shiba::AuthMode::Guest, std::nullopt, false, std::string("other-user")};

  SUBCASE("this machine already has the account's data: untouched, no pull, no push") {
    SyncFixture f;
    int asked = 0;
    nlohmann::json restored;
    std::vector<std::string> claimed;
    LoginResult r = run(f, guest, data, data, true, &asked, &restored, &claimed);
    CHECK(r.outcome == LoginOutcome::LocalDataKept);
    CHECK(f.server.requests().empty());
    CHECK(asked == 0);
    CHECK(restored.is_null());
  }
  SUBCASE("fresh machine: the cloud copy is restored") {
    SyncFixture f;
    f.server.reply("GET", "/rest/v1/user_data", 200,
                   R"([{"bundle":{"timers":[{"id":"cloud"}]},"total_tracked_ms":5,"updated_at":"2026-01-01"}])");
    int asked = 0;
    nlohmann::json restored;
    std::vector<std::string> claimed;
    LoginResult r = run(f, guest, data, empty, true, &asked, &restored, &claimed);
    CHECK(r.outcome == LoginOutcome::RestoredFromCloud);
    CHECK(restored["timers"][0]["id"] == "cloud");
    CHECK(asked == 0);
    CHECK(f.backups() == 0);
  }
  SUBCASE("empty account with unclaimed guest data: ask; yes adopts and claims") {
    SyncFixture f;
    f.server.reply("GET", "/rest/v1/user_data", 200, "[]");
    int asked = 0;
    nlohmann::json restored;
    std::vector<std::string> claimed;
    LoginResult r = run(f, guest, data, empty, true, &asked, &restored, &claimed);
    CHECK(r.outcome == LoginOutcome::AdoptedGuestData);
    CHECK(asked == 1);
    CHECK(restored == data);
    CHECK(claimed == std::vector<std::string>{"user-1"});
    CHECK(r.pushed);
    CHECK(nlohmann::json::parse(f.backupPosts().at(0).body)["bundle"]["timers"][0]["id"] == "t");
    CHECK(readLastBackupAt(*f.kv, "user-1") == f.clock());
  }
  SUBCASE("asked even when the cloud is unreachable; no leaves the account empty") {
    SyncFixture f;
    f.server.reply("GET", "/rest/v1/user_data", 503, R"({"message":"down"})");
    int asked = 0;
    nlohmann::json restored;
    std::vector<std::string> claimed;
    LoginResult r = run(f, guest, data, empty, false, &asked, &restored, &claimed);
    CHECK(r.pullFailed);
    CHECK(r.outcome == LoginOutcome::DeclinedGuestData);
    CHECK(asked == 1);
    CHECK(restored.is_null());
    CHECK(claimed.empty());
  }
  SUBCASE("guest data already claimed by another account is never offered") {
    SyncFixture f;
    f.server.reply("GET", "/rest/v1/user_data", 200, "[]");
    int asked = 0;
    nlohmann::json restored;
    std::vector<std::string> claimed;
    LoginResult r = run(f, claimedGuest, data, empty, true, &asked, &restored, &claimed);
    CHECK(r.outcome == LoginOutcome::StartedEmpty);
    CHECK(asked == 0);
    CHECK(restored.is_null());
  }
}

TEST_CASE("sync: a failed snapshot upload backs off instead of re-sending every tick") {
  SyncFixture f;
  f.server.reply("POST", "/rest/v1/user_data", 500, R"({"message":"boom"})");
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  FlushReport r = engine.flush(true);
  CHECK(r.backupDue);
  CHECK(r.error.has_value());
  CHECK(f.backups() == 1);
  // Every tick of the next 14 minutes: no new snapshot attempt.
  for (int i = 0; i < 14; ++i) {
    f.clock.advance(kMin);
    CHECK_FALSE(engine.flush(false).backupDue);
  }
  CHECK(f.backups() == 1);
  // 15 minutes after the failure it retries; a second failure waits 30 minutes.
  f.clock.advance(kMin);
  CHECK(engine.flush(false).backupDue);
  CHECK(f.backups() == 2);
  f.clock.advance(29 * kMin);
  CHECK_FALSE(engine.flush(false).backupDue);
  f.server.reply("POST", "/rest/v1/user_data", 201, "");
  f.clock.advance(kMin);
  r = engine.flush(false);
  CHECK(r.backupUploaded);
  CHECK(f.backups() == 3);
  // Then the normal 6-hour pacing.
  f.clock.advance(kMin);
  CHECK_FALSE(engine.flush(false).backupDue);
}

TEST_CASE("sync: caches are dropped after every backup attempt") {
  SyncFixture f;
  int finished = 0;
  auto source = f.source();
  source.backupFinished = [&finished] { ++finished; };
  PushEngine engine(f.client, "user-1", std::move(source), f.kv, f.options());
  f.server.reply("POST", "/rest/v1/user_data", 500, R"({"message":"boom"})");
  engine.flush(true);
  CHECK(finished == 1);  // failed
  f.server.reply("POST", "/rest/v1/user_data", 201, "");
  f.clock.advance(15 * kMin);
  CHECK(engine.flush(false).backupUploaded);
  CHECK(finished == 2);  // uploaded
  f.clock.advance(kMin);
  engine.flush(true);
  CHECK(finished == 2);  // leaderboards only
  f.clock.advance(7 * kHour);
  CHECK_FALSE(engine.flush(false).backupUploaded);
  CHECK(finished == 3);  // unchanged
}

TEST_CASE("sync: quitting sends leaderboards only, never the snapshot") {
  SyncFixture f;
  PushEngine engine(f.client, "user-1", f.source(), f.kv, f.options());
  engine.onQuit();
  CHECK(f.backups() == 0);
  CHECK(f.leaderboardRequests() == 2);
}
