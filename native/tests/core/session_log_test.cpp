// Incremental session-log reads (stores/session_log.hpp): appends come back
// alone; restores, edits, deletes and another database force a full read.
#include <doctest/doctest.h>

#include "core_data_support.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/session_log.hpp"
#include "shiba/core/stores/timers.hpp"

using namespace shiba;
using namespace shiba::core;

namespace {
constexpr TimeMs kT0 = 1765000000000;
constexpr int64_t kMin = 60000;

AppUsageSession app(const std::string& id, const std::string& name, int i) {
  return {id, name, "/Applications/" + name + ".app", kT0 + i * kMin, kT0 + (i + 1) * kMin, kMin};
}

std::vector<std::string> ids(const std::vector<AppUsageSession>& v) {
  std::vector<std::string> out;
  for (const auto& s : v) out.push_back(s.id);
  return out;
}

// What a reader holding a copy would end up with after applying `r`.
void apply(std::vector<AppUsageSession>& copy, SessionLogRead<AppUsageSession>&& r) {
  if (r.full) copy.clear();
  copy.insert(copy.end(), r.rows.begin(), r.rows.end());
}
}  // namespace

TEST_CASE("session log: append, no-op, edit, delete, restore, identity change") {
  test::ScratchDir dir("session-log");
  auto db = test::openTestDb(dir.path, false);
  REQUIRE(db);
  for (int i = 0; i < 3; ++i) REQUIRE(appendAppUsageSession(*db, app("a" + std::to_string(i), "Safari", i)));

  SessionLogCursor cursor;
  std::vector<AppUsageSession> copy;

  // First read is a full one.
  auto r = readAppUsageSessionsSince(*db, cursor);
  CHECK(r.full);
  CHECK(r.rows.size() == 3);
  apply(copy, std::move(r));
  CHECK(cursor.count == 3);
  CHECK(cursor.lastId == "a2");

  // Nothing changed: nothing comes back.
  r = readAppUsageSessionsSince(*db, cursor);
  CHECK_FALSE(r.full);
  CHECK(r.rows.empty());

  // Appends come back alone, in order.
  REQUIRE(appendAppUsageSession(*db, app("a3", "Code", 3)));
  REQUIRE(appendAppUsageSession(*db, app("a4", "Slack", 4)));
  r = readAppUsageSessionsSince(*db, cursor);
  CHECK_FALSE(r.full);
  CHECK(ids(r.rows) == std::vector<std::string>{"a3", "a4"});
  apply(copy, std::move(r));
  CHECK(ids(copy) == ids(listAppUsageSessions(*db)));

  SUBCASE("edit through the store helpers (epoch bump) forces a full read") {
    db->transaction([&] {
      db->exec("UPDATE app_usage_sessions SET duration_ms = 1 WHERE id = 'a1'");
      db->bumpTableEpoch("app_usage_sessions");  // what rows::update does
    });
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK(r.full);
    apply(copy, std::move(r));
    CHECK(copy[1].durationMs == 1);
  }

  SUBCASE("raw edit of the last row read forces a full read (id check)") {
    db->transaction([&] { db->exec("UPDATE app_usage_sessions SET id = 'zz' WHERE id = 'a4'"); });
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK(r.full);
    apply(copy, std::move(r));
    CHECK(copy.back().id == "zz");
  }

  SUBCASE("raw delete below the cursor forces a full read (count check), even with an append") {
    db->transaction([&] { db->exec("DELETE FROM app_usage_sessions WHERE id = 'a1'"); });
    REQUIRE(appendAppUsageSession(*db, app("a5", "Finder", 5)));
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK(r.full);
    apply(copy, std::move(r));
    CHECK(ids(copy) == std::vector<std::string>{"a0", "a2", "a3", "a4", "a5"});
  }

  SUBCASE("restore of the same size forces a full read (epoch)") {
    // replaceAll restarts seq at 1, so count and max(seq) alone would match.
    std::vector<AppUsageSession> other;
    for (int i = 0; i < 5; ++i) other.push_back(app("b" + std::to_string(i), "Terminal", i));
    REQUIRE(restoreAppUsageSessions(*db, other));
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK(r.full);
    apply(copy, std::move(r));
    CHECK(ids(copy) == ids(other));
    // And appends after the restore are incremental again.
    REQUIRE(appendAppUsageSession(*db, app("b5", "Terminal", 5)));
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK_FALSE(r.full);
    CHECK(ids(r.rows) == std::vector<std::string>{"b5"});
  }

  SUBCASE("clearing the table reads as a full, empty result") {
    REQUIRE(restoreAppUsageSessions(*db, {}));
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK(r.full);
    CHECK(r.rows.empty());
    CHECK(cursor.count == 0);
    REQUIRE(appendAppUsageSession(*db, app("c0", "Code", 0)));
    r = readAppUsageSessionsSince(*db, cursor);
    CHECK_FALSE(r.full);
    CHECK(r.rows.size() == 1);
  }

  SUBCASE("another database (identity switch) forces a full read") {
    test::ScratchDir dir2("session-log-2");
    auto db2 = test::openTestDb(dir2.path, false);
    REQUIRE(db2);
    // Same rows, same seqs: only the instance id tells them apart.
    REQUIRE(restoreAppUsageSessions(*db2, listAppUsageSessions(*db)));
    r = readAppUsageSessionsSince(*db2, cursor);
    CHECK(r.full);
    CHECK(r.rows.size() == 5);
  }
}

TEST_CASE("session log: coding sessions, timer sessions and imported days") {
  test::ScratchDir dir("session-log-others");
  auto db = test::openTestDb(dir.path, false);
  REQUIRE(db);

  SessionLogCursor coding;
  REQUIRE(appendCodingSession(*db, {"c1", "/p/a.ts", "a.ts", std::string("p"), "typescript", kT0, kT0 + kMin, kMin}));
  CHECK(readCodingSessionsSince(*db, coding).full);
  REQUIRE(appendCodingSession(*db, {"c2", "/p/b.ts", "b.ts", std::nullopt, "typescript", kT0 + kMin, kT0 + 2 * kMin, kMin}));
  auto c = readCodingSessionsSince(*db, coding);
  CHECK_FALSE(c.full);
  REQUIRE(c.rows.size() == 1);
  CHECK(c.rows[0].id == "c2");
  CHECK(c.rows[0].projectName == std::nullopt);
  REQUIRE(resetCodingSessions(*db));
  c = readCodingSessionsSince(*db, coding);
  CHECK(c.full);
  CHECK(c.rows.empty());

  // Timer sessions are written by pausing a running timer.
  SessionLogCursor timers;
  CHECK(readTimerSessionsSince(*db, timers).full);
  CHECK(readTimerSessionsSince(*db, timers).rows.empty());
  {
    test::FixedNow clock(kT0);
    auto t = createTimer(*db, {"Focus", "", std::nullopt});
    REQUIRE(t);
    startTimer(*db, t->id);
    clock.set(kT0 + 5 * kMin);
    pauseTimer(*db, t->id);
  }
  auto ts = readTimerSessionsSince(*db, timers);
  CHECK_FALSE(ts.full);
  REQUIRE(ts.rows.size() == 1);
  CHECK(ts.rows[0].durationMs == 5 * kMin);

  // Imported days have no id: replaced wholesale, which the epoch catches.
  SessionLogCursor imported;
  REQUIRE(replaceImportedCodingDays(*db, {{"2025-12-01", "go", 1000}, {"2025-12-02", "go", 2000}}));
  auto im = readImportedCodingDaysSince(*db, imported);
  CHECK(im.full);
  CHECK(im.rows.size() == 2);
  CHECK(readImportedCodingDaysSince(*db, imported).rows.empty());
  REQUIRE(replaceImportedCodingDays(*db, {{"2025-12-01", "go", 5}, {"2025-12-02", "go", 6}}));
  im = readImportedCodingDaysSince(*db, imported);
  CHECK(im.full);
  REQUIRE(im.rows.size() == 2);
  CHECK(im.rows[0].ms == 5);
}
