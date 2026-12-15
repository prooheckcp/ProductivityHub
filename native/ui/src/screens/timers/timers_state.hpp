// features/timers/useTimers.ts + TimersContext.tsx, and useOverlayPins: the
// cached timer list the Time Tracker screen renders from, with the actions the
// renderer called over IPC. The side effects main/ipc.ts added around the store
// calls happen here (core leaves them to callers):
//   create -> recordTimerCreated()           (achievements)
//   update -> delete the replaced photo
//   delete -> removeOverlayPin("t:<id>") + delete the photo
//   start  -> setOverlayPin("t:<id>", true)  (starting auto-pins)
// The list reloads on topics::kTimersChanged / kIdentityChanged, so changes
// made elsewhere (overlay, engine, sync) show up without polling.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::timers {

struct TimersState {
  std::vector<Timer> timers;
  bool loading = true;
};

// UI thread only. Subscribes on first use and reloads when a topic fired.
const TimersState& useTimers();
const Timer* findTimer(const std::string& id);

std::optional<Timer> createTimer(const TimerFormInput& input);
std::optional<Timer> updateTimer(const std::string& id, const TimerFormInput& patch);
void removeTimer(const std::string& id);
std::optional<Timer> startTimer(const std::string& id);
std::optional<Timer> pauseTimer(const std::string& id);
std::optional<Timer> resetTimer(const std::string& id);
std::optional<Timer> setManualTime(const std::string& id, int64_t ms);

// useOverlayPins(): keys "t:<id>" (count-up) and "c:<id>" (countdown).
bool isOverlayPinned(const std::string& key);
void toggleOverlayPin(const std::string& key);
void setOverlayPinned(const std::string& key, bool pinned);
void removeOverlayPinKey(const std::string& key);

}  // namespace shiba::ui::timers
