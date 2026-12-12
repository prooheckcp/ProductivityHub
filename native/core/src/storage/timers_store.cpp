#include <algorithm>
#include <cstdint>

#include "infra/text_util.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/session_log.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/rows.hpp"
#include "storage/store_internal.hpp"

namespace shiba::core {
namespace {

template <class T>
std::vector<T> readAll(Database& db) {
  std::vector<T> out;
  db.read([&] { out = rows::selectAll<T>(db); });
  return out;
}

template <class T>
std::vector<T> readOverlapping(Database& db, TimeMs startMs, TimeMs endMs) {
  std::vector<T> out;
  db.read([&] {
    // The unary pluses keep SQLite on the ended_at index: most ranges end near
    // now, so ended_at > start leaves few rows, while the planner would
    // otherwise walk the whole table in seq order.
    out = rows::select<T>(db, "WHERE ended_at > ?1 AND +started_at < ?2 ORDER BY +seq", [&](Statement& st) {
      st.bind(1, startMs).bind(2, endMs);
    });
  });
  return out;
}

// stores/session_log.hpp: rows appended since `cursor`, or the whole table
// when anything else changed.
template <class T>
SessionLogRead<T> readLogSince(Database& db, SessionLogCursor& cursor) {
  constexpr bool kHasId = requires(const T& v) { v.id; };
  static const std::string table = rows::Table<T>::kName;
  static const size_t seqColumn = rows::splitColumns(rows::Table<T>::kColumns).size();
  static const std::string countSql = "SELECT COUNT(*), COALESCE(MAX(seq), 0) FROM " + table;
  static const std::string idSql = "SELECT id FROM " + table + " WHERE seq = ?1";
  static const std::string rowsSql =
      "SELECT " + std::string(rows::Table<T>::kColumns) + ", seq FROM " + table + " WHERE seq > ?1 ORDER BY seq";
  SessionLogRead<T> out;
  db.read([&] {
    const uint64_t epoch = db.tableEpoch(table);
    int64_t count = 0, maxSeq = 0;
    {
      auto st = db.prepare(countSql);
      if (st.step()) {
        count = st.i64(0);
        maxSeq = st.i64(1);
      }
    }
    bool append = cursor.dbInstance == db.instanceId() && cursor.epoch == epoch && count >= cursor.count &&
                  maxSeq >= cursor.lastSeq;
    if (append && kHasId && cursor.lastSeq > 0) {
      auto st = db.prepare(idSql);
      st.bind(1, cursor.lastSeq);
      append = st.step() && st.str(0) == cursor.lastId;
    }
    if (append && count == cursor.count && maxSeq == cursor.lastSeq) return;  // nothing new

    int64_t lastSeq = append ? cursor.lastSeq : 0;
    auto readAfter = [&](int64_t after, std::vector<T>& into) {
      auto st = db.prepare(rowsSql);
      st.bind(1, after);
      while (st.step()) {
        into.push_back(rows::Table<T>::read(st));
        lastSeq = st.i64(static_cast<int>(seqColumn));
      }
    };
    if (append) {
      readAfter(cursor.lastSeq, out.rows);
      // A row deleted below the cursor (and not replaced by an append) shows as
      // a count that does not add up.
      if (cursor.count + static_cast<int64_t>(out.rows.size()) != count) append = false;
    }
    if (!append) {
      out.rows.clear();
      out.full = true;
      lastSeq = 0;
      readAfter(INT64_MIN, out.rows);
    }
    std::string lastId = cursor.lastId;
    if constexpr (kHasId) {
      if (!out.rows.empty()) lastId = out.rows.back().id;
      else if (out.full) lastId.clear();
    }
    cursor.dbInstance = db.instanceId();
    cursor.epoch = epoch;
    cursor.lastSeq = lastSeq;
    cursor.count = (out.full ? 0 : cursor.count) + static_cast<int64_t>(out.rows.size());
    cursor.lastId = std::move(lastId);
  });
  return out;
}

// Ends the in-flight running segment (if any), logging it for stats and folding
// it into accumulatedMs.
void finalizeRunningSession(Database& db, Timer& timer, TimeMs now) {
  if (!timer.runningSince) return;
  const int64_t durationMs = std::max<int64_t>(0, now - *timer.runningSince);
  if (durationMs > 0) {
    TimerSession s;
    s.id = newId();
    s.timerId = timer.id;
    s.timerName = timer.name;
    s.startedAt = *timer.runningSince;
    s.endedAt = now;
    s.durationMs = durationMs;
    rows::insert(db, s);
    timer.accumulatedMs += durationMs;
    internal::addToCounter(db, AchievementCategory::TimerUsage, durationMs);
  }
  timer.runningSince.reset();
}

template <class Fn>
std::optional<Timer> mutateTimer(Database& db, const Id& id, Fn&& fn) {
  std::optional<Timer> out;
  db.transaction([&] {
    Timer timer = rows::mustFindById<Timer>(db, id, "Timer");
    fn(timer);
    out = timer;
    db.notify(topics::kTimersChanged);
  });
  return out;
}

}  // namespace

// ---- timers.ts ---------------------------------------------------------------------

std::vector<Timer> listTimers(Database& db) { return readAll<Timer>(db); }
std::vector<TimerSession> listTimerSessions(Database& db) { return readAll<TimerSession>(db); }

bool restoreTimersData(Database& db, const std::vector<Timer>& timers, const std::vector<TimerSession>& sessions) {
  return db.transaction([&] {
    rows::replaceAll(db, timers);
    rows::replaceAll(db, sessions);
    db.notify(topics::kTimersChanged);
  });
}

std::optional<Timer> createTimer(Database& db, const TimerFormInput& input) {
  const TimeMs now = nowMs();
  Timer timer;
  timer.id = newId();
  const std::string name = text::jsTrim(input.name);
  timer.name = name.empty() ? "Untitled timer" : name;
  timer.description = text::jsTrim(input.description);
  timer.imagePath = input.imagePath;
  timer.createdAt = now;
  timer.updatedAt = now;
  std::optional<Timer> out;
  db.transaction([&] {
    rows::insert(db, timer);
    out = timer;
    db.notify(topics::kTimersChanged);
  });
  return out;
}

std::optional<Timer> updateTimer(Database& db, const Id& id, const TimerFormInput& patch) {
  return mutateTimer(db, id, [&](Timer& timer) {
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) timer.name = name;
    timer.description = text::jsTrim(patch.description);
    timer.imagePath = patch.imagePath;
    timer.updatedAt = nowMs();
    rows::update(db, timer);
  });
}

bool deleteTimer(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<Timer>(db, id);
    db.notify(topics::kTimersChanged);
  });
}

std::optional<Timer> startTimer(Database& db, const Id& id) {
  return mutateTimer(db, id, [&](Timer& timer) {
    if (!timer.runningSince) {
      timer.runningSince = nowMs();
      timer.updatedAt = *timer.runningSince;
    }
    rows::update(db, timer);
  });
}

std::optional<Timer> pauseTimer(Database& db, const Id& id) {
  return mutateTimer(db, id, [&](Timer& timer) {
    finalizeRunningSession(db, timer, nowMs());
    timer.updatedAt = nowMs();
    rows::update(db, timer);
    internal::checkTimerLinkedTasks(db, timer.id, timer.accumulatedMs);
  });
}

std::optional<Timer> resetTimer(Database& db, const Id& id) {
  return mutateTimer(db, id, [&](Timer& timer) {
    const TimeMs now = nowMs();
    finalizeRunningSession(db, timer, now);
    timer.accumulatedMs = 0;
    timer.lastResetAt = now;
    timer.updatedAt = now;
    rows::update(db, timer);
  });
}

std::optional<Timer> setManualTime(Database& db, const Id& id, int64_t ms) {
  return mutateTimer(db, id, [&](Timer& timer) {
    const TimeMs now = nowMs();
    finalizeRunningSession(db, timer, now);
    timer.accumulatedMs = std::max<int64_t>(0, ms);
    timer.updatedAt = now;
    rows::update(db, timer);
    internal::checkTimerLinkedTasks(db, timer.id, timer.accumulatedMs);
  });
}

std::vector<TimerSession> listTimerSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs) {
  return readOverlapping<TimerSession>(db, startMs, endMs);
}

std::vector<TimerSession> listTimerSessionsForTimer(Database& db, const Id& timerId) {
  std::vector<TimerSession> out;
  db.read([&] {
    out = rows::select<TimerSession>(db, "WHERE timer_id = ?1 ORDER BY seq", [&](Statement& st) { st.bind(1, timerId); });
  });
  return out;
}

// ---- appUsage.ts -------------------------------------------------------------------

std::vector<AppUsageSession> listAppUsageSessions(Database& db) { return readAll<AppUsageSession>(db); }

bool appendAppUsageSession(Database& db, const AppUsageSession& session) {
  const bool devTools = isDevToolsApp(session.appName);
  const bool game = isGameApp(session.appName);
  return db.transaction([&] {
    rows::insert(db, session);
    if (devTools) internal::addToCounter(db, AchievementCategory::Devtools, session.durationMs);
    if (game) internal::addToCounter(db, AchievementCategory::Games, session.durationMs);
    db.notify(topics::kAppUsageChanged);
  });
}

bool restoreAppUsageSessions(Database& db, const std::vector<AppUsageSession>& sessions) {
  return db.transaction([&] {
    rows::replaceAll(db, sessions);
    db.notify(topics::kAppUsageChanged);
  });
}

SessionLogRead<AppUsageSession> readAppUsageSessionsSince(Database& db, SessionLogCursor& cursor) {
  return readLogSince<AppUsageSession>(db, cursor);
}
SessionLogRead<CodingSession> readCodingSessionsSince(Database& db, SessionLogCursor& cursor) {
  return readLogSince<CodingSession>(db, cursor);
}
SessionLogRead<TimerSession> readTimerSessionsSince(Database& db, SessionLogCursor& cursor) {
  return readLogSince<TimerSession>(db, cursor);
}
SessionLogRead<ImportedCodingDay> readImportedCodingDaysSince(Database& db, SessionLogCursor& cursor) {
  return readLogSince<ImportedCodingDay>(db, cursor);
}

std::vector<AppUsageSession> listAppUsageSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs) {
  return readOverlapping<AppUsageSession>(db, startMs, endMs);
}

std::vector<AppUsageSession> listAppUsageSessionsForApp(Database& db, const std::string& appName) {
  std::vector<AppUsageSession> out;
  db.read([&] {
    out = rows::select<AppUsageSession>(db, "WHERE app_name = ?1 ORDER BY seq",
                                        [&](Statement& st) { st.bind(1, appName); });
  });
  return out;
}

// ---- codeSessions.ts ---------------------------------------------------------------

std::vector<CodingSession> listCodingSessions(Database& db) { return readAll<CodingSession>(db); }

bool appendCodingSession(Database& db, const CodingSession& session) {
  return db.transaction([&] {
    rows::insert(db, session);
    internal::addToCounter(db, AchievementCategory::Coding, session.durationMs);
    db.notify(topics::kCodeSessionsChanged);
  });
}

bool restoreCodingSessions(Database& db, const std::vector<CodingSession>& sessions) {
  return db.transaction([&] {
    rows::replaceAll(db, sessions);
    db.notify(topics::kCodeSessionsChanged);
  });
}

bool resetCodingSessions(Database& db) { return restoreCodingSessions(db, {}); }

std::vector<CodingSession> listCodingSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs) {
  return readOverlapping<CodingSession>(db, startMs, endMs);
}

std::vector<CodingSession> listCodingSessionsForLanguage(Database& db, const std::string& language) {
  std::vector<CodingSession> out;
  db.read([&] {
    out = rows::select<CodingSession>(db, "WHERE language = ?1 ORDER BY seq",
                                      [&](Statement& st) { st.bind(1, language); });
  });
  return out;
}

// ---- importedCoding.ts -------------------------------------------------------------
// Deliberately separate from coding sessions: years of imported day totals never
// change and must not ride along with the per-minute session appends.

std::vector<ImportedCodingDay> listImportedCodingDays(Database& db) { return readAll<ImportedCodingDay>(db); }

bool replaceImportedCodingDays(Database& db, const std::vector<ImportedCodingDay>& days) {
  return db.transaction([&] {
    rows::replaceAll(db, days);
    db.notify(topics::kCodeSessionsChanged);
  });
}

WakaTimeImportState getWakaTimeImportState(Database& db) {
  WakaTimeImportState out;
  db.read([&] {
    if (auto raw = rows::kvGet(db, rows::kKvWakaTimeImport)) {
      out = rows::fromJsonText<WakaTimeImportState>(*raw);
    }
  });
  return out;
}

bool setWakaTimeImportState(Database& db, const WakaTimeImportState& state) {
  return db.transaction([&] {
    rows::kvSet(db, rows::kKvWakaTimeImport, rows::toJsonText(state));
    db.notify(topics::kCodeSessionsChanged);
  });
}

}  // namespace shiba::core
