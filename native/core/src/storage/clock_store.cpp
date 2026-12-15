#include <algorithm>

#include "infra/text_util.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/rows.hpp"

namespace shiba::core {
namespace {

template <class T, class Fn>
std::optional<T> mutate(Database& db, const Id& id, const char* label, Fn&& fn) {
  std::optional<T> out;
  db.transaction([&] {
    T item = rows::mustFindById<T>(db, id, label);
    fn(item);
    rows::update(db, item);
    out = item;
    db.notify(topics::kClockChanged);
  });
  return out;
}

template <class T>
std::vector<T> readAll(Database& db) {
  std::vector<T> out;
  db.read([&] { out = rows::selectAll<T>(db); });
  return out;
}

template <class T>
bool replace(Database& db, const std::vector<T>& items) {
  return db.transaction([&] {
    rows::replaceAll(db, items);
    db.notify(topics::kClockChanged);
  });
}

}  // namespace

// ---- Alarms -----------------------------------------------------------------------

std::vector<Alarm> listAlarms(Database& db) { return readAll<Alarm>(db); }
bool restoreAlarms(Database& db, const std::vector<Alarm>& alarms) { return replace(db, alarms); }

std::optional<Alarm> createAlarm(Database& db, const AlarmFormInput& input) {
  const TimeMs now = nowMs();
  Alarm a;
  a.id = newId();
  const std::string name = text::jsTrim(input.name);
  a.name = name.empty() ? "Alarm" : name;
  a.hour = input.hour;
  a.minute = input.minute;
  a.repeat = input.repeat;
  a.daysOfWeek = input.daysOfWeek;
  a.enabled = input.enabled;
  a.createdAt = now;
  a.updatedAt = now;
  std::optional<Alarm> out;
  db.transaction([&] {
    rows::insert(db, a);
    out = a;
    db.notify(topics::kClockChanged);
  });
  return out;
}

std::optional<Alarm> updateAlarm(Database& db, const Id& id, const AlarmFormInput& patch) {
  return mutate<Alarm>(db, id, "Alarm", [&](Alarm& a) {
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) a.name = name;
    a.hour = patch.hour;
    a.minute = patch.minute;
    a.repeat = patch.repeat;
    a.daysOfWeek = patch.daysOfWeek;
    a.enabled = patch.enabled;
    a.updatedAt = nowMs();
  });
}

bool deleteAlarm(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<Alarm>(db, id);
    db.notify(topics::kClockChanged);
  });
}

bool markAlarmTriggered(Database& db, const Id& id) {
  return mutate<Alarm>(db, id, "Alarm", [&](Alarm& a) {
           a.lastTriggeredAt = nowMs();
           if (a.repeat == AlarmRepeat::Once) a.enabled = false;
         })
      .has_value();
}

std::vector<Alarm> findDueAlarms(Database& db, TimeMs now) {
  const LocalTime lt = toLocal(now);
  std::vector<Alarm> out;
  for (auto& alarm : listAlarms(db)) {
    if (!alarm.enabled) continue;
    if (alarm.hour != lt.hour || alarm.minute != lt.minute) continue;
    const bool dayMatches = alarm.daysOfWeek.empty() ||
                            std::find(alarm.daysOfWeek.begin(), alarm.daysOfWeek.end(), lt.weekday) !=
                                alarm.daysOfWeek.end();
    if (!dayMatches) continue;
    if (alarm.lastTriggeredAt && now - *alarm.lastTriggeredAt < 55'000) continue;
    out.push_back(std::move(alarm));
  }
  return out;
}

// ---- Countdown timers --------------------------------------------------------------

std::vector<CountdownTimer> listCountdownTimers(Database& db) { return readAll<CountdownTimer>(db); }
bool restoreCountdownTimers(Database& db, const std::vector<CountdownTimer>& timers) { return replace(db, timers); }

std::optional<CountdownTimer> createCountdownTimer(Database& db, const CountdownTimerFormInput& input) {
  const TimeMs now = nowMs();
  const int64_t durationMs = std::max<int64_t>(1000, input.durationMs);
  CountdownTimer t;
  t.id = newId();
  const std::string name = text::jsTrim(input.name);
  t.name = name.empty() ? "Timer" : name;
  t.durationMs = durationMs;
  t.remainingMs = durationMs;
  t.status = CountdownTimerStatus::Idle;
  t.createdAt = now;
  t.updatedAt = now;
  std::optional<CountdownTimer> out;
  db.transaction([&] {
    rows::insert(db, t);
    out = t;
    db.notify(topics::kClockChanged);
  });
  return out;
}

bool deleteCountdownTimer(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<CountdownTimer>(db, id);
    db.notify(topics::kClockChanged);
  });
}

std::optional<CountdownTimer> startCountdownTimer(Database& db, const Id& id) {
  return mutate<CountdownTimer>(db, id, "Countdown timer", [&](CountdownTimer& t) {
    const TimeMs now = nowMs();
    if (t.status != CountdownTimerStatus::Running) {
      const int64_t remaining = t.remainingMs > 0 ? t.remainingMs : t.durationMs;
      t.remainingMs = remaining;
      t.endsAt = now + remaining;
      t.status = CountdownTimerStatus::Running;
      t.updatedAt = now;
    }
  });
}

std::optional<CountdownTimer> pauseCountdownTimer(Database& db, const Id& id) {
  return mutate<CountdownTimer>(db, id, "Countdown timer", [&](CountdownTimer& t) {
    const TimeMs now = nowMs();
    if (t.status == CountdownTimerStatus::Running && t.endsAt) t.remainingMs = std::max<int64_t>(0, *t.endsAt - now);
    t.status = CountdownTimerStatus::Paused;
    t.endsAt.reset();
    t.updatedAt = now;
  });
}

std::optional<CountdownTimer> restartCountdownTimer(Database& db, const Id& id) {
  return mutate<CountdownTimer>(db, id, "Countdown timer", [&](CountdownTimer& t) {
    t.remainingMs = t.durationMs;
    t.status = CountdownTimerStatus::Idle;
    t.endsAt.reset();
    t.updatedAt = nowMs();
  });
}

std::vector<CountdownTimer> finalizeExpiredCountdownTimers(Database& db, TimeMs now) {
  std::vector<CountdownTimer> justFinished;
  db.transaction([&] {
    justFinished.clear();
    auto timers = rows::select<CountdownTimer>(db, "WHERE status = 'running' AND ends_at IS NOT NULL AND ends_at <= ?1 ORDER BY seq",
                                               [&](Statement& st) { st.bind(1, now); });
    for (auto& t : timers) {
      t.status = CountdownTimerStatus::Finished;
      t.remainingMs = 0;
      t.endsAt.reset();
      t.updatedAt = now;
      rows::update(db, t);
      justFinished.push_back(t);
    }
    if (!justFinished.empty()) db.notify(topics::kClockChanged);
  });
  return justFinished;
}

}  // namespace shiba::core
