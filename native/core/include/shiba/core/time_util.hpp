// Time helpers that behave like JavaScript `Date` in the user's local time zone,
// so day/week/month maths ported from the TypeScript app gives identical results.
// All timestamps are milliseconds since the Unix epoch (Date.now()).
#pragma once

#include <cstdint>
#include <string>

namespace shiba::core {

using TimeMs = int64_t;

// Date.now(). Overridable in tests via setNowForTesting().
TimeMs nowMs();
void setNowForTesting(TimeMs fixedNow);  // pass 0 to restore the real clock

// The broken-down local time of a timestamp, like the Date getters.
struct LocalTime {
  int year = 1970;
  int month = 0;     // 0-11, like Date.getMonth()
  int day = 1;       // 1-31, like Date.getDate()
  int hour = 0;
  int minute = 0;
  int second = 0;
  int ms = 0;
  int weekday = 4;   // 0=Sunday..6=Saturday, like Date.getDay()
};

LocalTime toLocal(TimeMs t);

// Like `new Date(year, month, day, hour, minute, second, ms).getTime()`: fields
// may overflow or go negative and are normalised the same way (month 12 is
// January of the next year, day 0 is the last day of the previous month).
TimeMs fromLocal(int year, int month, int day, int hour = 0, int minute = 0, int second = 0, int ms = 0);

// Common derived values.
TimeMs startOfLocalDay(TimeMs t);               // setHours(0, 0, 0, 0)
TimeMs addLocalDays(TimeMs t, int days);        // setDate(getDate() + days), keeps wall-clock time
TimeMs startOfLocalMonth(TimeMs t);
int daysInLocalMonth(int year, int month);      // month 0-11

// Formatting used for keys (not for display; display formatting lives in ui/).
std::string localDateKey(TimeMs t);  // 'YYYY-MM-DD' in local time
std::string utcDateKey(TimeMs t);    // 'YYYY-MM-DD' in UTC, like toISOString().slice(0, 10)
std::string isoWeekKey(TimeMs t);    // UTC ISO week, e.g. '2026-W29' (matches Postgres IYYY-"W"IW)
std::string toIsoString(TimeMs t);   // Date.toISOString(): 'YYYY-MM-DDTHH:MM:SS.mmmZ'
// Parses an ISO 8601 / RFC 3339 timestamp ('2026-07-09T08:04:00.000Z',
// '2026-07-09T17:04:00+09:00', or a date-only '2026-07-09' as UTC midnight).
// Returns 0 when the string cannot be parsed.
TimeMs parseIsoString(const std::string& s);

}  // namespace shiba::core
