#include <algorithm>
#include <cmath>

#include "shiba/core/achievements.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/store_internal.hpp"

namespace shiba::core {
namespace internal {

int64_t jsRound(double v) { return static_cast<int64_t>(std::floor(v + 0.5)); }

AchievementProgress loadProgress(Database& db) {
  AchievementProgress p;
  {
    auto st = db.prepare(
        "SELECT timers_created, tasks_completed, dev_tools_ms, timer_usage_ms, coding_ms, notes_created, "
        "note_cells_created, gaming_ms FROM achievement_counters WHERE id = 1");
    if (st.step()) {
      p.timersCreated = st.i64(0);
      p.tasksCompleted = st.i64(1);
      p.devToolsMs = st.i64(2);
      p.timerUsageMs = st.i64(3);
      p.codingMs = st.i64(4);
      p.notesCreated = st.i64(5);
      p.noteCellsCreated = st.i64(6);
      p.gamingMs = st.i64(7);
    }
  }
  auto st = db.prepare("SELECT achievement_id, unlocked_at FROM achievement_unlocks");
  while (st.step()) p.unlocked[st.str(0)] = st.i64(1);
  return p;
}

namespace {

void saveCounters(Database& db, const AchievementProgress& p) {
  auto st = db.prepare(
      "INSERT INTO achievement_counters (id, timers_created, tasks_completed, dev_tools_ms, timer_usage_ms, "
      "coding_ms, notes_created, note_cells_created, gaming_ms) VALUES (1, ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8) "
      "ON CONFLICT(id) DO UPDATE SET timers_created = ?1, tasks_completed = ?2, dev_tools_ms = ?3, "
      "timer_usage_ms = ?4, coding_ms = ?5, notes_created = ?6, note_cells_created = ?7, gaming_ms = ?8");
  st.bind(1, p.timersCreated).bind(2, p.tasksCompleted).bind(3, p.devToolsMs).bind(4, p.timerUsageMs);
  st.bind(5, p.codingMs).bind(6, p.notesCreated).bind(7, p.noteCellsCreated).bind(8, p.gamingMs);
  st.run();
}

void insertUnlock(Database& db, const std::string& id, TimeMs at) {
  auto st = db.prepare(
      "INSERT INTO achievement_unlocks (achievement_id, unlocked_at) VALUES (?1, ?2) "
      "ON CONFLICT(achievement_id) DO UPDATE SET unlocked_at = excluded.unlocked_at");
  st.bind(1, id).bind(2, at);
  st.run();
}

int64_t& counterFor(AchievementProgress& p, AchievementCategory c) {
  switch (c) {
    case AchievementCategory::Timers: return p.timersCreated;
    case AchievementCategory::Tasks: return p.tasksCompleted;
    case AchievementCategory::TimerUsage: return p.timerUsageMs;
    case AchievementCategory::Coding: return p.codingMs;
    case AchievementCategory::Notes: return p.notesCreated;
    case AchievementCategory::NoteCells: return p.noteCellsCreated;
    case AchievementCategory::Games: return p.gamingMs;
    case AchievementCategory::Devtools: break;
  }
  return p.devToolsMs;
}

// unlockNewly + notifyUnlocked.
void unlockNewly(Database& db, AchievementProgress& progress, AchievementCategory category) {
  const int64_t count = achievementCurrentFor(progress, category);
  nlohmann::json ids = nlohmann::json::array();
  for (const auto& def : achievementDefs()) {
    if (def.category == category && count >= def.threshold && !progress.unlocked.count(def.id)) {
      const TimeMs now = nowMs();
      progress.unlocked[def.id] = now;
      insertUnlock(db, def.id, now);
      ids.push_back(def.id);
    }
  }
  if (!ids.empty()) db.notify(topics::kAchievementsUnlocked, ids);
}

}  // namespace

AchievementProgress addToCounter(Database& db, AchievementCategory category, int64_t delta) {
  AchievementProgress progress = loadProgress(db);
  counterFor(progress, category) += delta;
  unlockNewly(db, progress, category);
  saveCounters(db, progress);
  return progress;
}

}  // namespace internal

namespace {

AchievementProgress record(Database& db, AchievementCategory category, int64_t delta) {
  AchievementProgress out;
  if (!db.transaction([&] { out = internal::addToCounter(db, category, delta); })) {
    db.read([&] { out = internal::loadProgress(db); });
  }
  return out;
}

}  // namespace

AchievementProgress getAchievementProgress(Database& db) {
  AchievementProgress out;
  db.read([&] { out = internal::loadProgress(db); });
  return out;
}

AchievementProgress recordTimerCreated(Database& db) { return record(db, AchievementCategory::Timers, 1); }
AchievementProgress recordTaskCompleted(Database& db) { return record(db, AchievementCategory::Tasks, 1); }
AchievementProgress recordNoteCreated(Database& db) { return record(db, AchievementCategory::Notes, 1); }

AchievementProgress recordCellsCreated(Database& db, int64_t delta) {
  if (delta <= 0) return getAchievementProgress(db);
  return record(db, AchievementCategory::NoteCells, delta);
}

AchievementProgress recordTaskUncompleted(Database& db) {
  AchievementProgress out;
  db.transaction([&] {
    out = internal::loadProgress(db);
    out.tasksCompleted = std::max<int64_t>(0, out.tasksCompleted - 1);
    internal::saveCounters(db, out);
  });
  return out;
}

AchievementProgress recordDevToolsUsage(Database& db, int64_t deltaMs) {
  return record(db, AchievementCategory::Devtools, deltaMs);
}
AchievementProgress recordGamingUsage(Database& db, int64_t deltaMs) {
  return record(db, AchievementCategory::Games, deltaMs);
}
AchievementProgress recordTimerUsage(Database& db, int64_t deltaMs) {
  return record(db, AchievementCategory::TimerUsage, deltaMs);
}
AchievementProgress recordCodingUsage(Database& db, int64_t deltaMs) {
  return record(db, AchievementCategory::Coding, deltaMs);
}

bool restoreAchievementProgress(Database& db, const AchievementProgress& progress) {
  return db.transaction([&] {
    internal::saveCounters(db, progress);
    db.exec("DELETE FROM achievement_unlocks");
    for (const auto& [id, at] : progress.unlocked) internal::insertUnlock(db, id, at);
  });
}

bool resetCodingProgress(Database& db) {
  return db.transaction([&] {
    AchievementProgress p = internal::loadProgress(db);
    p.codingMs = 0;
    internal::saveCounters(db, p);
  });
}

}  // namespace shiba::core
