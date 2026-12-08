#include <algorithm>

#include "infra/text_util.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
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
    out = rows::select<T>(db, "WHERE ended_at > ?1 AND started_at < ?2 ORDER BY seq", [&](Statement& st) {
      st.bind(1, startMs).bind(2, endMs);
    });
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
