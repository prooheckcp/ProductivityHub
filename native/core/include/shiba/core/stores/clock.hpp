// Alarms and countdown timers (src/main/store/clock.ts). See timers.hpp for the
// conventions. Publishes topics::kClockChanged.
// Caller side effect (main/ipc.ts): deleteCountdownTimer -> removeOverlayPin("c:<id>").
#pragma once

#include <optional>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// ---- Alarms
std::vector<Alarm> listAlarms(Database& db);
bool restoreAlarms(Database& db, const std::vector<Alarm>& alarms);
std::optional<Alarm> createAlarm(Database& db, const AlarmFormInput& input);
std::optional<Alarm> updateAlarm(Database& db, const Id& id, const AlarmFormInput& patch);
bool deleteAlarm(Database& db, const Id& id);
// Background watcher calls this once an alarm fires; one-time alarms disable themselves.
bool markAlarmTriggered(Database& db, const Id& id);
// Enabled alarms whose hour:minute matches `now` (local time) on a matching
// weekday that haven't fired in the last 55 s.
std::vector<Alarm> findDueAlarms(Database& db, TimeMs now);

// ---- Countdown timers
std::vector<CountdownTimer> listCountdownTimers(Database& db);
bool restoreCountdownTimers(Database& db, const std::vector<CountdownTimer>& timers);
std::optional<CountdownTimer> createCountdownTimer(Database& db, const CountdownTimerFormInput& input);
bool deleteCountdownTimer(Database& db, const Id& id);
// Play/resume from wherever remainingMs sits.
std::optional<CountdownTimer> startCountdownTimer(Database& db, const Id& id);
std::optional<CountdownTimer> pauseCountdownTimer(Database& db, const Id& id);
// Back to the full duration, stopped.
std::optional<CountdownTimer> restartCountdownTimer(Database& db, const Id& id);
// Watcher tick: running timers that crossed zero become 'finished'; returns them.
std::vector<CountdownTimer> finalizeExpiredCountdownTimers(Database& db, TimeMs now);

}  // namespace shiba::core
