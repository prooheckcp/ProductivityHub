// String forms of every enum in models.hpp. The strings are exactly the
// TypeScript string-literal union members from src/shared/types.ts, so JSON
// files, exports and the Supabase bundle keep their format.
//
//   toString(TaskStatus::InProgress)            -> "in_progress"
//   fromString<TaskStatus>("in_progress")       -> TaskStatus::InProgress
//   fromString<TaskStatus>("nope")              -> std::nullopt
#pragma once

#include <optional>
#include <string_view>

#include "shiba/core/models.hpp"

namespace shiba {

const char* toString(WakaTimeImportStatus v);
const char* toString(StatsRangeKey v);
const char* toString(AppDetailRange v);
const char* toString(FontChoice v);
const char* toString(TaskPriority v);
const char* toString(TaskStatus v);
const char* toString(RecurrenceMode v);
const char* toString(RecurrenceCalendarMode v);
const char* toString(AlarmRepeat v);
const char* toString(CountdownTimerStatus v);
const char* toString(CalendarSource v);
const char* toString(CalendarRecurrenceFreq v);
const char* toString(GoogleCalendarStatus v);
const char* toString(AchievementCategory v);
const char* toString(NoteBlockType v);
const char* toString(NoteFileKind v);
const char* toString(AuthMode v);
const char* toString(LeaderboardPeriod v);

// Only the explicit specialisations below exist.
template <class E>
std::optional<E> fromString(std::string_view s);

template <> std::optional<WakaTimeImportStatus> fromString<WakaTimeImportStatus>(std::string_view s);
template <> std::optional<StatsRangeKey> fromString<StatsRangeKey>(std::string_view s);
template <> std::optional<AppDetailRange> fromString<AppDetailRange>(std::string_view s);
template <> std::optional<FontChoice> fromString<FontChoice>(std::string_view s);
template <> std::optional<TaskPriority> fromString<TaskPriority>(std::string_view s);
template <> std::optional<TaskStatus> fromString<TaskStatus>(std::string_view s);
template <> std::optional<RecurrenceMode> fromString<RecurrenceMode>(std::string_view s);
template <> std::optional<RecurrenceCalendarMode> fromString<RecurrenceCalendarMode>(std::string_view s);
template <> std::optional<AlarmRepeat> fromString<AlarmRepeat>(std::string_view s);
template <> std::optional<CountdownTimerStatus> fromString<CountdownTimerStatus>(std::string_view s);
template <> std::optional<CalendarSource> fromString<CalendarSource>(std::string_view s);
template <> std::optional<CalendarRecurrenceFreq> fromString<CalendarRecurrenceFreq>(std::string_view s);
template <> std::optional<GoogleCalendarStatus> fromString<GoogleCalendarStatus>(std::string_view s);
template <> std::optional<AchievementCategory> fromString<AchievementCategory>(std::string_view s);
template <> std::optional<NoteBlockType> fromString<NoteBlockType>(std::string_view s);
template <> std::optional<NoteFileKind> fromString<NoteFileKind>(std::string_view s);
template <> std::optional<AuthMode> fromString<AuthMode>(std::string_view s);
template <> std::optional<LeaderboardPeriod> fromString<LeaderboardPeriod>(std::string_view s);

}  // namespace shiba
