// Port of src/renderer/src/features/calendar/calendarGrid.ts: day arithmetic,
// view windows, timeline item builders and the time-grid overlap layout.
// The toLocale*-based formatting helpers (formatTime, formatViewTitle,
// formatDayHeading) are not here: they are display strings and belong to the
// UI's translation layer.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core::calgrid {

inline constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
inline constexpr int kMinutesPerDay = 24 * 60;
// 0 = Sunday, matching the weekday labels the alarms feature already uses.
inline constexpr int kWeekStartsOn = 0;
inline constexpr std::array<const char*, 7> kWeekdayLabels = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
inline constexpr int kMonthGridWeeks = 6;

enum class CalendarViewMode { Month, Week, Day, Agenda };
inline constexpr std::array<CalendarViewMode, 4> kCalendarViews = {CalendarViewMode::Month, CalendarViewMode::Week,
                                                                   CalendarViewMode::Day, CalendarViewMode::Agenda};

// ---- Day arithmetic ----
// All of it goes through the local date constructor rather than millisecond
// offsets, so a day that is 23 or 25 hours long (DST) still lands on midnight.
TimeMs startOfDay(TimeMs ms);
TimeMs addDays(TimeMs ms, int days);
// Clamps to the last day of the target month (Jan 31 + 1 month = Feb 28). Like
// the TS, the result keeps hours and minutes but drops seconds and ms.
TimeMs addMonths(TimeMs ms, int months);
TimeMs startOfWeek(TimeMs ms);
TimeMs startOfMonth(TimeMs ms);
TimeMs atHour(TimeMs dayStartMs, int hour);  // DST-safe
bool isSameDay(TimeMs a, TimeMs b);
bool isToday(TimeMs ms, TimeMs now);
// The 6-week block a month view draws.
TimeMs monthGridStart(TimeMs anchorMs);

struct TimeWindow {
  TimeMs startMs = 0;
  TimeMs endMs = 0;
};
// The span a view needs loaded.
TimeWindow viewWindow(CalendarViewMode view, TimeMs anchorMs);
TimeMs stepAnchor(CalendarViewMode view, TimeMs anchorMs, int direction);  // direction -1 | 1

// ---- Unified timeline items ----

enum class CalendarItemSource { Local, Google, Alarm, Task };

// Everything the grid can draw. Alarms and task deadlines ride alongside real
// events so the tab answers "what is happening today" in one place.
struct CalendarItem {
  std::string key;  // unique per occurrence
  CalendarItemSource source = CalendarItemSource::Local;
  std::string title;
  TimeMs startMs = 0;
  TimeMs endMs = 0;
  bool allDay = false;
  std::string colorHex;
  std::string location;
  Opt<Id> eventId;     // null for alarms and tasks
  Opt<Id> calendarId;
  bool readOnly = false;
  bool pendingSync = false;
  bool recurring = false;
  Opt<Id> alarmId;
  Opt<Id> taskId;
  bool done = false;      // finished task deadlines are drawn as done
  bool dragging = false;  // set only on the copy being dragged
};

// Events (expanded to occurrences) that overlap the window, for visible calendars.
std::vector<CalendarItem> buildEventItems(const std::vector<CalendarEvent>& events,
                                          const std::vector<CalendarCollection>& calendars, TimeMs windowStartMs,
                                          TimeMs windowEndMs);
// Alarm rings inside the window, as read-only items. `now` hides past rings of
// one-time alarms.
std::vector<CalendarItem> buildAlarmItems(const std::vector<Alarm>& alarms, TimeMs windowStartMs, TimeMs windowEndMs,
                                          TimeMs now);
// Task deadlines falling inside the window, as read-only items.
std::vector<CalendarItem> buildTaskItems(const std::vector<Task>& tasks, TimeMs windowStartMs, TimeMs windowEndMs);

// ---- Per-day bucketing ----

// Items overlapping the day: all-day first, then by start, then by title
// (localeCompare, exact for ASCII titles).
std::vector<CalendarItem> itemsOnDay(const std::vector<CalendarItem>& items, TimeMs dayStartMs);
// True when the item covers the whole of this day, so a time label is noise.
bool spansWholeDay(const CalendarItem& item, TimeMs dayStartMs);

// ---- Time-grid layout ----

struct PositionedItem {
  CalendarItem item;
  double topPct = 0;  // percentages of the day column
  double heightPct = 0;
  int column = 0;     // side-by-side placement for overlapping items
  int columns = 1;
};

// Place a day's timed items, splitting overlapping ones into side-by-side
// columns the way Google's day/week grid does. Items are swept in start order
// and grouped into clusters of transitively overlapping blocks; each cluster is
// packed into the fewest columns that keep its members from sharing space.
// Every member of a cluster reports the cluster's column count.
std::vector<PositionedItem> layoutDayItems(const std::vector<CalendarItem>& items, TimeMs dayStartMs);
// Items to show in a day's all-day strip.
std::vector<CalendarItem> allDayItems(const std::vector<CalendarItem>& items, TimeMs dayStartMs);
// Snap a timestamp to the nearest slot, for click-to-create on the grid.
TimeMs snapToSlot(TimeMs ms, int slotMinutes = 30);

}  // namespace shiba::core::calgrid
