#include "screens/clock/alarm_math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "shiba/core/time_util.hpp"

namespace shiba::ui::clock {

std::optional<int64_t> msUntilNextFire(const Alarm& alarm, TimeMs now) {
  if (!alarm.enabled) return std::nullopt;
  // No day picked (a plain "once" alarm) fires at the next occurrence of this
  // time on any day — checking all 7 candidates and taking the closest one
  // naturally resolves to "today" if the time hasn't passed yet, else tomorrow.
  static const std::vector<int> kAllDays = {0, 1, 2, 3, 4, 5, 6};
  const std::vector<int>& days = alarm.daysOfWeek.empty() ? kAllDays : alarm.daysOfWeek;
  const core::LocalTime lt = core::toLocal(now);
  std::optional<int64_t> best;
  for (int day : days) {
    const int dayDelta = ((day - lt.weekday) % 7 + 7) % 7;
    TimeMs candidate = core::fromLocal(lt.year, lt.month, lt.day + dayDelta, alarm.hour, alarm.minute, 0, 0);
    if (candidate <= now) {
      const core::LocalTime c = core::toLocal(candidate);
      candidate = core::fromLocal(c.year, c.month, c.day + 7, c.hour, c.minute, c.second, c.ms);
    }
    const int64_t diff = candidate - now;
    if (!best || diff < *best) best = diff;
  }
  return best;
}

std::string formatCountdown(int64_t ms) {
  const int64_t totalMinutes = static_cast<int64_t>(std::llround(static_cast<double>(ms) / 60000.0));
  const int64_t days = totalMinutes / (60 * 24);
  const int64_t hours = (totalMinutes % (60 * 24)) / 60;
  const int64_t minutes = totalMinutes % 60;
  char buf[64];
  if (days > 0) {
    std::snprintf(buf, sizeof buf, "in %lldd %lldh", static_cast<long long>(days), static_cast<long long>(hours));
  } else if (hours > 0) {
    std::snprintf(buf, sizeof buf, "in %lldh %lldm", static_cast<long long>(hours), static_cast<long long>(minutes));
  } else if (minutes > 0) {
    std::snprintf(buf, sizeof buf, "in %lldm", static_cast<long long>(minutes));
  } else {
    return "in <1m";
  }
  return buf;
}

std::string formatNextFire(const Alarm& alarm, TimeMs now) {
  const auto ms = msUntilNextFire(alarm, now);
  return ms ? formatCountdown(*ms) : std::string("Off");
}

std::string formatAlarmTime(int hour, int minute) {
  const char* period = hour >= 12 ? "PM" : "AM";
  const int displayHour = hour % 12 == 0 ? 12 : hour % 12;
  char buf[32];
  std::snprintf(buf, sizeof buf, "%d:%02d %s", displayHour, minute, period);
  return buf;
}

int64_t msUntilAlarmTextChanges(const std::vector<Alarm>& alarms, TimeMs now) {
  constexpr int64_t kHour = 60 * 60 * 1000;
  int64_t best = -1;
  for (const Alarm& a : alarms) {
    const auto ms = msUntilNextFire(a, now);
    if (!ms) continue;
    // Math.round(ms / 60000) flips when ms crosses a half-minute mark.
    int64_t next = ((*ms - 30000) % 60000 + 60000) % 60000 + 1;
    if (*ms > kHour) next = std::min(next, *ms - kHour + 1);
    if (*ms <= 1000) next = std::min<int64_t>(next, *ms + 1000);  // fired: rolls to the next occurrence
    if (best < 0 || next < best) best = next;
  }
  return best;
}

}  // namespace shiba::ui::clock
