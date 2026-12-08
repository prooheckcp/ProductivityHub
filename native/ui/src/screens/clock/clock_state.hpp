// features/clock/useClock.ts + ClockContext.tsx: cached alarms and countdown
// timers with the IPC actions, including main/ipc.ts's side effects:
//   deleteCountdownTimer -> removeOverlayPin("c:<id>")
//   startCountdownTimer  -> setOverlayPin("c:<id>", true)
// The TS polled every 3 s to see the background watcher finish countdowns and
// disable one-time alarms; here the lists reload on topics::kClockChanged
// (published by markAlarmTriggered / finalizeExpiredCountdownTimers when the
// engine applies the watcher's actions) and kIdentityChanged.
#pragma once

#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::clock {

struct ClockState {
  std::vector<Alarm> alarms;
  std::vector<CountdownTimer> countdownTimers;
  bool loading = true;
};

// UI thread only. Subscribes on first use and reloads when a topic fired.
const ClockState& useClock();

void createAlarm(const AlarmFormInput& input);
void updateAlarm(const std::string& id, const AlarmFormInput& patch);
void removeAlarm(const std::string& id);
void setAlarmEnabled(const Alarm& alarm, bool enabled);
void createCountdownTimer(const CountdownTimerFormInput& input);
void removeCountdownTimer(const std::string& id);
void startCountdownTimer(const std::string& id);
void pauseCountdownTimer(const std::string& id);
void restartCountdownTimer(const std::string& id);

}  // namespace shiba::ui::clock
