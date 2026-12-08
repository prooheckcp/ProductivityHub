// Port of src/shared/calendarRecurrence.ts.
//
// Recurrence lives in core because two very different callers need the exact
// same answer: the UI (drawing occurrences on the grid) and the engine (firing
// reminder notifications for them). If they disagreed, an event would render on
// a day it never notifies for.
//
// Only events this app owns are expanded here. Google's recurring events are
// fetched with `singleEvents=true`, so they arrive already expanded — one stored
// row per instance — and never reach this code. (For the same reason the
// TypeScript has no RRULE *parser*; only generation is ported.)
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

inline constexpr int64_t kCalendarDayMs = 24LL * 60 * 60 * 1000;
inline constexpr std::array<const char*, 7> kWeekdayShort = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// One concrete instance of an event on the timeline.
struct CalendarOccurrence {
  std::string key;  // "<eventId>:<startMs>", stable identity for reminder bookkeeping
  Id eventId;
  TimeMs startMs = 0;
  TimeMs endMs = 0;  // exclusive
};

// The fields of CalendarEvent recurrence expansion reads (TS: Pick<CalendarEvent, ...>).
struct RecurringEventRef {
  Id id;
  TimeMs startMs = 0;
  TimeMs endMs = 0;
  Opt<CalendarRecurrence> recurrence;
};

inline RecurringEventRef recurringRef(const CalendarEvent& e) { return {e.id, e.startMs, e.endMs, e.recurrence}; }

CalendarRecurrence emptyCalendarRecurrence(CalendarRecurrenceFreq freq = CalendarRecurrenceFreq::Weekly);

// Every occurrence of `event` that overlaps [windowStartMs, windowEndMs).
// Overlap (not containment) is the test, so a multi-day event still shows up on
// a week that contains only its middle.
std::vector<CalendarOccurrence> expandOccurrences(const RecurringEventRef& event, TimeMs windowStartMs,
                                                  TimeMs windowEndMs);
inline std::vector<CalendarOccurrence> expandOccurrences(const CalendarEvent& event, TimeMs windowStartMs,
                                                         TimeMs windowEndMs) {
  return expandOccurrences(recurringRef(event), windowStartMs, windowEndMs);
}

// The first occurrence starting at or after `fromMs`, or nullopt if the series is
// already over. Used by the reminder watcher, which only cares about what's next.
Opt<CalendarOccurrence> nextOccurrenceAfter(const RecurringEventRef& event, TimeMs fromMs);
inline Opt<CalendarOccurrence> nextOccurrenceAfter(const CalendarEvent& event, TimeMs fromMs) {
  return nextOccurrenceAfter(recurringRef(event), fromMs);
}

// The `recurrence` array Google's API expects. Returns {} for a one-off.
std::vector<std::string> toRRuleLines(const Opt<CalendarRecurrence>& recurrence);

// Human-readable summary for chips and list rows, e.g. "Every 2 weeks on Mon, Wed".
// The until date uses the en-US short date format (M/D/YYYY) the TS gets from
// toLocaleDateString() on an English system; the UI may localise it.
std::string describeCalendarRecurrence(const Opt<CalendarRecurrence>& recurrence);

}  // namespace shiba::core
