#include "shiba/core/recurrence.hpp"

#include <algorithm>

#include "shiba/core/time_util.hpp"

namespace shiba::core {
namespace {

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
const char* const kWeekdayAbbr[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

int64_t basePeriodMs(RecurrenceMode mode) {
  switch (mode) {
    case RecurrenceMode::Daily: return kDayMs;
    case RecurrenceMode::Weekly: return 7 * kDayMs;
    case RecurrenceMode::Biweekly: return 14 * kDayMs;
    case RecurrenceMode::Monthly: return 30 * kDayMs;
    case RecurrenceMode::Custom: break;
  }
  return kDayMs;
}

bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// The next calendar day (at local midnight) after `from` that matches the custom
// schedule. Starts from the day AFTER `from` so a same-day completion doesn't
// immediately re-fire. Falls back to +1 day if nothing is selected.
TimeMs nextCustomOccurrence(const Recurrence& r, TimeMs from) {
  const LocalTime anchor = toLocal(from);
  for (int i = 1; i <= 366; ++i) {
    const TimeMs day = fromLocal(anchor.year, anchor.month, anchor.day + i, 0, 0, 0, 0);
    const LocalTime lt = toLocal(day);
    const bool matches = r.calendarMode == RecurrenceCalendarMode::Week ? contains(r.daysOfWeek, lt.weekday)
                                                                         : contains(r.daysOfMonth, lt.day);
    if (matches) return day;
  }
  return from + kDayMs;
}

}  // namespace

Recurrence emptyRecurrence(RecurrenceMode mode) {
  Recurrence r;
  r.mode = mode;
  r.calendarMode = RecurrenceCalendarMode::Week;
  return r;
}

bool isRecurrenceValid(const std::optional<Recurrence>& recurrence) {
  if (!recurrence) return false;
  if (recurrence->mode != RecurrenceMode::Custom) return true;
  return recurrence->calendarMode == RecurrenceCalendarMode::Week ? !recurrence->daysOfWeek.empty()
                                                                  : !recurrence->daysOfMonth.empty();
}

TimeMs computeNextDueAt(const Recurrence& recurrence, TimeMs completedAt) {
  if (recurrence.mode != RecurrenceMode::Custom) {
    return completedAt + basePeriodMs(recurrence.mode) - kRecurrenceToleranceMs;
  }
  return nextCustomOccurrence(recurrence, completedAt) - kRecurrenceToleranceMs;
}

std::string describeRecurrence(const Recurrence& r) {
  switch (r.mode) {
    case RecurrenceMode::Daily: return "Daily";
    case RecurrenceMode::Weekly: return "Weekly";
    case RecurrenceMode::Biweekly: return "Every 2 weeks";
    case RecurrenceMode::Monthly: return "Monthly";
    case RecurrenceMode::Custom: break;
  }
  if (r.calendarMode == RecurrenceCalendarMode::Week) {
    if (r.daysOfWeek.empty()) return "Custom";
    if (r.daysOfWeek.size() == 7) return "Every day";
    std::vector<int> days = r.daysOfWeek;
    std::sort(days.begin(), days.end());
    std::string out;
    for (size_t i = 0; i < days.size(); ++i) {
      if (i) out += " \xC2\xB7 ";  // " · "
      // WEEKDAY_ABBR[d] is undefined (joined as "") outside 0..6.
      if (days[i] >= 0 && days[i] <= 6) out += kWeekdayAbbr[days[i]];
    }
    return out;
  }
  if (r.daysOfMonth.empty()) return "Custom";
  std::vector<int> days = r.daysOfMonth;
  std::sort(days.begin(), days.end());
  std::string out = "Day ";
  for (size_t i = 0; i < days.size(); ++i) {
    if (i) out += ", ";
    out += std::to_string(days[i]);
  }
  return out;
}

}  // namespace shiba::core
