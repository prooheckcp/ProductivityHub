// JSON conversion for every model in models.hpp, using the TypeScript key names.
//
// Writing:
//   - Keys come out in the order of src/shared/types.ts (which is also the order
//     the TypeScript store functions create objects in), so with
//     nlohmann::ordered_json and dumpLikeJs() the output matches
//     JSON.stringify(value, null, 2) byte for byte for ordinary data.
//   - Nullable TypeScript fields (`T | null`, std::optional here) are written as
//     null, because the TypeScript code tests them with `=== null`. Only the
//     genuinely optional TypeScript fields (`key?: T`: CodeStatsEntry.language,
//     StatsEntry.appPath/category, StatsQuery.startMs/endMs/category) are left
//     out when unset, the way JSON.stringify drops undefined.
//   - Integral doubles are written as integers (JS prints 2, not 2.0).
//
// Reading is tolerant: missing or wrongly typed fields keep their defaults,
// unknown fields are ignored, and the normalisation the TypeScript stores apply
// on load is applied here (store/todo.ts normalizeTask/normalizeProject,
// store/notes.ts normalizeNote, store/calendar.ts normalizeEvent, the settings
// and achievement defaults).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"

namespace shiba {

#define SHIBA_DECLARE_JSON(Type)                                 \
  void to_json(nlohmann::json& j, const Type& v);                \
  void to_json(nlohmann::ordered_json& j, const Type& v);        \
  void from_json(const nlohmann::json& j, Type& v);              \
  void from_json(const nlohmann::ordered_json& j, Type& v);

SHIBA_DECLARE_JSON(Timer)
SHIBA_DECLARE_JSON(TimerSession)
SHIBA_DECLARE_JSON(TimerFormInput)
SHIBA_DECLARE_JSON(AppUsageSession)
SHIBA_DECLARE_JSON(CodingSession)
SHIBA_DECLARE_JSON(CodeStatsEntry)
SHIBA_DECLARE_JSON(CodeStatsResult)
SHIBA_DECLARE_JSON(ImportedCodingDay)
SHIBA_DECLARE_JSON(LanguageMs)
SHIBA_DECLARE_JSON(WakaTimeImportSummary)
SHIBA_DECLARE_JSON(WakaTimeImportState)
SHIBA_DECLARE_JSON(CodeTrackerCurrent)
SHIBA_DECLARE_JSON(CodeTrackerStatus)
SHIBA_DECLARE_JSON(StatsEntry)
SHIBA_DECLARE_JSON(StatsQuery)
SHIBA_DECLARE_JSON(StatsResult)
SHIBA_DECLARE_JSON(AppDetailQuery)
SHIBA_DECLARE_JSON(TodoStatsEntry)
SHIBA_DECLARE_JSON(TodoStatsResult)
SHIBA_DECLARE_JSON(AppDetailBucket)
SHIBA_DECLARE_JSON(TimeDetail)
SHIBA_DECLARE_JSON(AppDetailResult)
SHIBA_DECLARE_JSON(TimerDetailResult)
SHIBA_DECLARE_JSON(LanguageDetailResult)
SHIBA_DECLARE_JSON(AppSettings)
SHIBA_DECLARE_JSON(Project)
SHIBA_DECLARE_JSON(ProjectFormInput)
SHIBA_DECLARE_JSON(Category)
SHIBA_DECLARE_JSON(CategoryFormInput)
SHIBA_DECLARE_JSON(Recurrence)
SHIBA_DECLARE_JSON(Task)
SHIBA_DECLARE_JSON(TaskFormInput)
SHIBA_DECLARE_JSON(Alarm)
SHIBA_DECLARE_JSON(AlarmFormInput)
SHIBA_DECLARE_JSON(CountdownTimer)
SHIBA_DECLARE_JSON(CountdownTimerFormInput)
SHIBA_DECLARE_JSON(CalendarRecurrence)
SHIBA_DECLARE_JSON(CalendarCollection)
SHIBA_DECLARE_JSON(CalendarEvent)
SHIBA_DECLARE_JSON(CalendarEventFormInput)
SHIBA_DECLARE_JSON(CalendarReminder)
SHIBA_DECLARE_JSON(GoogleCalendarState)
SHIBA_DECLARE_JSON(AchievementDef)
SHIBA_DECLARE_JSON(AchievementProgress)
SHIBA_DECLARE_JSON(AchievementSummary)
SHIBA_DECLARE_JSON(RecentProjectLink)
SHIBA_DECLARE_JSON(RecentNoteLink)
SHIBA_DECLARE_JSON(HomeSummary)
SHIBA_DECLARE_JSON(DrawingStroke)
SHIBA_DECLARE_JSON(NoteBlock)
SHIBA_DECLARE_JSON(NoteGroup)
SHIBA_DECLARE_JSON(Note)
SHIBA_DECLARE_JSON(NoteFormInput)
SHIBA_DECLARE_JSON(NoteGroupFormInput)
SHIBA_DECLARE_JSON(NoteFile)
SHIBA_DECLARE_JSON(NoteFileFormInput)
SHIBA_DECLARE_JSON(AuthState)
SHIBA_DECLARE_JSON(Profile)
SHIBA_DECLARE_JSON(LeaderboardEntry)
SHIBA_DECLARE_JSON(DataBundle)

#undef SHIBA_DECLARE_JSON

namespace core {

// JSON.stringify(value, null, 2): two-space indent, UTF-8 kept as is, invalid
// UTF-8 replaced instead of throwing. No trailing newline.
std::string dumpLikeJs(const nlohmann::ordered_json& value);
std::string dumpLikeJs(const nlohmann::json& value);

// Parses text; std::nullopt (and *error set) when it is not valid JSON.
std::optional<nlohmann::json> parseJson(const std::string& text, std::string* error = nullptr);

// A notes.json array as store/notes.ts loads it: legacy notes ({content,
// images, pdfs}) become blocks, and a missing `order` becomes the array index.
std::vector<Note> notesFromJson(const nlohmann::json& array);

// The legacy-note conversion on its own (store/notes.ts contentToBlocks):
// paragraphs split on blank lines, trimmed, empty ones dropped.
std::vector<NoteBlock> contentToBlocks(const std::string& content);

// Number as JavaScript would store it: integral values become JSON integers.
nlohmann::json jsNumber(double v);

}  // namespace core
}  // namespace shiba
