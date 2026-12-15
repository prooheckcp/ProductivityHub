// Port of src/shared/timeMath.ts: live elapsed/remaining time for timers.
#pragma once

#include <algorithm>
#include <cstdint>

#include "shiba/core/models.hpp"

namespace shiba::core {

inline int64_t currentElapsedMs(int64_t accumulatedMs, const Opt<TimeMs>& runningSince, TimeMs now) {
  return accumulatedMs + (runningSince ? std::max<int64_t>(0, now - *runningSince) : 0);
}

inline int64_t currentElapsedMs(const Timer& timer, TimeMs now) {
  return currentElapsedMs(timer.accumulatedMs, timer.runningSince, now);
}

inline int64_t currentElapsedMs(const Task& task, TimeMs now) {
  return currentElapsedMs(task.accumulatedMs, task.runningSince, now);
}

inline int64_t currentRemainingMs(const CountdownTimer& timer, TimeMs now) {
  if (timer.status == CountdownTimerStatus::Running && timer.endsAt) {
    return std::max<int64_t>(0, *timer.endsAt - now);
  }
  return timer.remainingMs;
}

}  // namespace shiba::core
