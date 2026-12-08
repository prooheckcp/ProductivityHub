// Port of features/clock/alarmMath.ts (core::logic has findDueAlarms for the
// watcher, not these display helpers).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::clock {

inline constexpr std::array<const char*, 7> kWeekdayLabels = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// Milliseconds until this alarm's next scheduled fire, or nullopt if it's off.
std::optional<int64_t> msUntilNextFire(const Alarm& alarm, TimeMs now);
std::string formatCountdown(int64_t ms);
std::string formatNextFire(const Alarm& alarm, TimeMs now);
std::string formatAlarmTime(int hour, int minute);

// Milliseconds until formatCountdown(msUntilNextFire()) can next change for
// any enabled alarm (or until one enters the one-hour widget window); -1 if none.
int64_t msUntilAlarmTextChanges(const std::vector<Alarm>& alarms, TimeMs now);

}  // namespace shiba::ui::clock
