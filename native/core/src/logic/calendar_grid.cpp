#include "shiba/core/logic/calendar_grid.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "logic/js_compat.hpp"
#include "shiba/core/logic/calendar_recurrence.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core::calgrid {

TimeMs startOfDay(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  return fromLocal(d.year, d.month, d.day);
}

TimeMs addDays(TimeMs ms, int days) {
  const LocalTime d = toLocal(ms);
  return fromLocal(d.year, d.month, d.day + days, d.hour, d.minute, d.second, d.ms);
}

TimeMs addMonths(TimeMs ms, int months) {
  const LocalTime d = toLocal(ms);
  // Clamp to the last day of the target month so navigating from Jan 31 lands on
  // Feb 28 instead of skipping into March.
  const int targetMonthLength = daysInLocalMonth(d.year, d.month + months);
  return fromLocal(d.year, d.month + months, std::min(d.day, targetMonthLength), d.hour, d.minute);
}

TimeMs startOfWeek(TimeMs ms) {
  const TimeMs day = startOfDay(ms);
  const int shift = (toLocal(day).weekday - kWeekStartsOn + 7) % 7;
  return addDays(day, -shift);
}

TimeMs startOfMonth(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  return fromLocal(d.year, d.month, 1);
}

TimeMs atHour(TimeMs dayStartMs, int hour) {
  const LocalTime d = toLocal(dayStartMs);
  return fromLocal(d.year, d.month, d.day, hour);
}

bool isSameDay(TimeMs a, TimeMs b) { return startOfDay(a) == startOfDay(b); }
bool isToday(TimeMs ms, TimeMs now) { return isSameDay(ms, now); }
TimeMs monthGridStart(TimeMs anchorMs) { return startOfWeek(startOfMonth(anchorMs)); }

TimeWindow viewWindow(CalendarViewMode view, TimeMs anchorMs) {
  switch (view) {
    case CalendarViewMode::Month: {
      const TimeMs start = monthGridStart(anchorMs);
      return {start, addDays(start, kMonthGridWeeks * 7)};
    }
    case CalendarViewMode::Week: {
      const TimeMs start = startOfWeek(anchorMs);
      return {start, addDays(start, 7)};
    }
    case CalendarViewMode::Day: {
      const TimeMs start = startOfDay(anchorMs);
      return {start, addDays(start, 1)};
    }
    case CalendarViewMode::Agenda: {
      // Agenda looks forward, which is what a schedule list is for.
      const TimeMs start = startOfDay(anchorMs);
      return {start, addDays(start, 30)};
    }
  }
  return {anchorMs, anchorMs};
}

TimeMs stepAnchor(CalendarViewMode view, TimeMs anchorMs, int direction) {
  switch (view) {
    case CalendarViewMode::Month: return addMonths(anchorMs, direction);
    case CalendarViewMode::Week: return addDays(anchorMs, 7 * direction);
    case CalendarViewMode::Day: return addDays(anchorMs, direction);
    case CalendarViewMode::Agenda: return addDays(anchorMs, 30 * direction);
  }
  return anchorMs;
}

// ---- Unified timeline items ----

std::vector<CalendarItem> buildEventItems(const std::vector<CalendarEvent>& events,
                                          const std::vector<CalendarCollection>& calendars, TimeMs windowStartMs,
                                          TimeMs windowEndMs) {
  std::unordered_map<Id, const CalendarCollection*> byId;
  for (const CalendarCollection& c : calendars) byId[c.id] = &c;
  std::vector<CalendarItem> items;

  for (const CalendarEvent& event : events) {
    const auto it = byId.find(event.calendarId);
    // An event whose calendar is gone or hidden simply isn't drawn.
    if (it == byId.end() || !it->second->visible) continue;
    const CalendarCollection& calendar = *it->second;
    const std::string colorHex = calendarColorHex(event.color ? event.color : Opt<std::string>(calendar.color));

    for (const CalendarOccurrence& occ : expandOccurrences(event, windowStartMs, windowEndMs)) {
      CalendarItem item;
      item.key = occ.key;
      item.source = event.source == CalendarSource::Google ? CalendarItemSource::Google : CalendarItemSource::Local;
      item.title = event.title;
      item.startMs = occ.startMs;
      item.endMs = occ.endMs;
      item.allDay = event.allDay;
      item.colorHex = colorHex;
      item.location = event.location;
      item.eventId = event.id;
      item.calendarId = event.calendarId;
      item.readOnly = calendar.readOnly;
      item.pendingSync = event.pendingSync;
      item.recurring = event.recurrence.has_value() || event.recurringEventId.has_value();
      items.push_back(std::move(item));
    }
  }
  return items;
}

namespace {

// How long an alarm's / task deadline's block is drawn as. They are instants,
// but a zero-height block would be invisible on the time grid.
constexpr int64_t kAlarmBlockMs = 30 * 60 * 1000;
constexpr int64_t kTaskBlockMs = 30 * 60 * 1000;

// Deadlines are colour-coded by urgency rather than taking one flat colour:
// the whole reason to put them on the calendar is to see what's about to bite.
const char* taskPriorityColor(TaskPriority p) {
  switch (p) {
    case TaskPriority::Urgent: return "red";
    case TaskPriority::High: return "orange";
    case TaskPriority::Medium: return "blue";
    case TaskPriority::Low: return "slate";
  }
  return "blue";
}

}  // namespace

std::vector<CalendarItem> buildAlarmItems(const std::vector<Alarm>& alarms, TimeMs windowStartMs, TimeMs windowEndMs,
                                          TimeMs now) {
  std::vector<CalendarItem> items;
  for (const Alarm& alarm : alarms) {
    if (!alarm.enabled) continue;
    const std::vector<int> days = !alarm.daysOfWeek.empty() ? alarm.daysOfWeek : std::vector<int>{0, 1, 2, 3, 4, 5, 6};

    for (TimeMs dayStart = startOfDay(windowStartMs); dayStart < windowEndMs; dayStart = addDays(dayStart, 1)) {
      const LocalTime day = toLocal(dayStart);
      if (std::find(days.begin(), days.end(), day.weekday) == days.end()) continue;
      const TimeMs ring = fromLocal(day.year, day.month, day.day, alarm.hour, alarm.minute);
      if (ring < windowStartMs || ring >= windowEndMs) continue;
      // A one-time alarm only has one ring left in it, so drawing it on every
      // matching weekday would promise repeats that will never happen.
      if (alarm.repeat == AlarmRepeat::Once && ring < now) continue;

      CalendarItem item;
      item.key = "alarm:" + alarm.id + ":" + std::to_string(ring);
      item.source = CalendarItemSource::Alarm;
      item.title = alarm.name;
      item.startMs = ring;
      item.endMs = ring + kAlarmBlockMs;
      item.colorHex = calendarColorHex(std::string("amber"));
      item.readOnly = true;
      item.recurring = alarm.repeat == AlarmRepeat::Weekly;
      item.alarmId = alarm.id;
      items.push_back(std::move(item));

      if (alarm.repeat == AlarmRepeat::Once) break;
    }
  }
  return items;
}

std::vector<CalendarItem> buildTaskItems(const std::vector<Task>& tasks, TimeMs windowStartMs, TimeMs windowEndMs) {
  std::vector<CalendarItem> items;
  for (const Task& task : tasks) {
    if (!task.deadline) continue;
    if (*task.deadline < windowStartMs || *task.deadline >= windowEndMs) continue;
    CalendarItem item;
    item.key = "task:" + task.id;
    item.source = CalendarItemSource::Task;
    item.title = task.name;
    item.startMs = *task.deadline;
    item.endMs = *task.deadline + kTaskBlockMs;
    item.colorHex = calendarColorHex(std::string(taskPriorityColor(task.priority)));
    // Rescheduling a deadline is a To-Do decision with its own side effects
    // (recurrence, notifications), so the calendar shows it but doesn't own it.
    item.readOnly = true;
    item.recurring = task.recurrence.has_value();
    item.taskId = task.id;
    item.done = task.status == TaskStatus::Finished;
    items.push_back(std::move(item));
  }
  return items;
}

// ---- Per-day bucketing ----

std::vector<CalendarItem> itemsOnDay(const std::vector<CalendarItem>& items, TimeMs dayStartMs) {
  const TimeMs dayEnd = addDays(dayStartMs, 1);
  std::vector<CalendarItem> out;
  for (const CalendarItem& item : items) {
    if (item.startMs < dayEnd && item.endMs > dayStartMs) out.push_back(item);
  }
  std::stable_sort(out.begin(), out.end(), [](const CalendarItem& a, const CalendarItem& b) {
    // All-day first, then chronological — the order Google uses.
    if (a.allDay != b.allDay) return a.allDay;
    if (a.startMs != b.startMs) return a.startMs < b.startMs;
    return js::localeCompare(a.title, b.title) < 0;
  });
  return out;
}

bool spansWholeDay(const CalendarItem& item, TimeMs dayStartMs) {
  return item.allDay || (item.startMs <= dayStartMs && item.endMs >= addDays(dayStartMs, 1));
}

// ---- Time-grid layout ----

std::vector<PositionedItem> layoutDayItems(const std::vector<CalendarItem>& items, TimeMs dayStartMs) {
  // Smallest block height, as a share of the day. Without a floor, a 5-minute
  // event renders as an unreadable sliver.
  const double minHeightPct = (20.0 / kMinutesPerDay) * 100;
  const TimeMs dayEndMs = addDays(dayStartMs, 1);
  std::vector<CalendarItem> timed;
  for (const CalendarItem& item : items) {
    if (!spansWholeDay(item, dayStartMs)) timed.push_back(item);
  }
  std::stable_sort(timed.begin(), timed.end(), [](const CalendarItem& a, const CalendarItem& b) {
    if (a.startMs != b.startMs) return a.startMs < b.startMs;
    return a.endMs > b.endMs;
  });

  std::vector<PositionedItem> positioned;
  std::vector<PositionedItem> cluster;
  TimeMs clusterEnd = js::kNegInf;
  // Per-column running end time, so a block can reuse a column that has freed up.
  std::vector<TimeMs> columnEnds;

  auto flush = [&] {
    const int columns = columnEnds.empty() ? 1 : static_cast<int>(columnEnds.size());
    for (PositionedItem& entry : cluster) entry.columns = columns;
    positioned.insert(positioned.end(), cluster.begin(), cluster.end());
    cluster.clear();
    columnEnds.clear();
    clusterEnd = js::kNegInf;
  };

  for (const CalendarItem& item : timed) {
    const TimeMs start = std::max(item.startMs, dayStartMs);
    const TimeMs end = std::min(std::max(item.endMs, start + 60000), dayEndMs);

    // No overlap with anything in the current cluster — that cluster is done.
    if (start >= clusterEnd && !cluster.empty()) flush();

    int column = -1;
    for (size_t i = 0; i < columnEnds.size(); ++i) {
      if (columnEnds[i] <= start) {
        column = static_cast<int>(i);
        break;
      }
    }
    if (column == -1) {
      column = static_cast<int>(columnEnds.size());
      columnEnds.push_back(end);
    } else {
      columnEnds[static_cast<size_t>(column)] = end;
    }

    const double topPct = (static_cast<double>(start - dayStartMs) / static_cast<double>(kDayMs)) * 100;
    const double rawHeight = (static_cast<double>(end - start) / static_cast<double>(kDayMs)) * 100;
    const double heightPct = std::max(minHeightPct, rawHeight);
    PositionedItem p;
    p.item = item;
    p.topPct = topPct;
    p.heightPct = std::min(heightPct, 100 - topPct);
    p.column = column;
    p.columns = 1;
    cluster.push_back(std::move(p));
    clusterEnd = std::max(clusterEnd, end);
  }
  if (!cluster.empty()) flush();
  return positioned;
}

std::vector<CalendarItem> allDayItems(const std::vector<CalendarItem>& items, TimeMs dayStartMs) {
  std::vector<CalendarItem> out;
  for (const CalendarItem& item : items) {
    if (spansWholeDay(item, dayStartMs)) out.push_back(item);
  }
  return out;
}

TimeMs snapToSlot(TimeMs ms, int slotMinutes) {
  const int64_t slotMs = static_cast<int64_t>(slotMinutes) * 60000;
  return static_cast<TimeMs>(js::mathRound(static_cast<double>(ms) / static_cast<double>(slotMs))) * slotMs;
}

}  // namespace shiba::core::calgrid
