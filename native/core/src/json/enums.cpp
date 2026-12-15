#include "shiba/core/enums.hpp"

#include <utility>

namespace shiba {
namespace {

template <class E, size_t N>
const char* nameOf(const std::pair<E, const char*> (&table)[N], E v) {
  for (const auto& [e, s] : table) {
    if (e == v) return s;
  }
  return table[0].second;
}

template <class E, size_t N>
std::optional<E> valueOf(const std::pair<E, const char*> (&table)[N], std::string_view s) {
  for (const auto& [e, name] : table) {
    if (s == name) return e;
  }
  return std::nullopt;
}

const std::pair<WakaTimeImportStatus, const char*> kWakaTimeImportStatus[] = {
    {WakaTimeImportStatus::Idle, "idle"},
    {WakaTimeImportStatus::Pending, "pending"},
    {WakaTimeImportStatus::Done, "done"},
    {WakaTimeImportStatus::Error, "error"}};
const std::pair<StatsRangeKey, const char*> kStatsRangeKey[] = {
    {StatsRangeKey::Day1, "1d"}, {StatsRangeKey::Day7, "7d"}, {StatsRangeKey::Day30, "30d"},
    {StatsRangeKey::All, "all"}, {StatsRangeKey::Custom, "custom"}};
const std::pair<AppDetailRange, const char*> kAppDetailRange[] = {
    {AppDetailRange::Today, "today"}, {AppDetailRange::Week, "week"}, {AppDetailRange::Month, "month"},
    {AppDetailRange::Year, "year"},   {AppDetailRange::All, "all"}};
const std::pair<FontChoice, const char*> kFontChoice[] = {
    {FontChoice::System, "system"}, {FontChoice::Serif, "serif"}, {FontChoice::Rounded, "rounded"},
    {FontChoice::Mono, "mono"},     {FontChoice::Comic, "comic"}, {FontChoice::Arial, "arial"}};
const std::pair<TaskPriority, const char*> kTaskPriority[] = {
    {TaskPriority::Low, "low"}, {TaskPriority::Medium, "medium"}, {TaskPriority::High, "high"},
    {TaskPriority::Urgent, "urgent"}};
const std::pair<TaskStatus, const char*> kTaskStatus[] = {
    {TaskStatus::Todo, "todo"},
    {TaskStatus::InProgress, "in_progress"},
    {TaskStatus::UnderReview, "under_review"},
    {TaskStatus::Finished, "finished"}};
const std::pair<RecurrenceMode, const char*> kRecurrenceMode[] = {
    {RecurrenceMode::Daily, "daily"},     {RecurrenceMode::Weekly, "weekly"}, {RecurrenceMode::Biweekly, "biweekly"},
    {RecurrenceMode::Monthly, "monthly"}, {RecurrenceMode::Custom, "custom"}};
const std::pair<RecurrenceCalendarMode, const char*> kRecurrenceCalendarMode[] = {
    {RecurrenceCalendarMode::Week, "week"}, {RecurrenceCalendarMode::Month, "month"}};
const std::pair<AlarmRepeat, const char*> kAlarmRepeat[] = {{AlarmRepeat::Once, "once"},
                                                            {AlarmRepeat::Weekly, "weekly"}};
const std::pair<CountdownTimerStatus, const char*> kCountdownTimerStatus[] = {
    {CountdownTimerStatus::Idle, "idle"},
    {CountdownTimerStatus::Running, "running"},
    {CountdownTimerStatus::Paused, "paused"},
    {CountdownTimerStatus::Finished, "finished"}};
const std::pair<CalendarSource, const char*> kCalendarSource[] = {{CalendarSource::Local, "local"},
                                                                  {CalendarSource::Google, "google"}};
const std::pair<CalendarRecurrenceFreq, const char*> kCalendarRecurrenceFreq[] = {
    {CalendarRecurrenceFreq::Daily, "daily"},
    {CalendarRecurrenceFreq::Weekly, "weekly"},
    {CalendarRecurrenceFreq::Monthly, "monthly"},
    {CalendarRecurrenceFreq::Yearly, "yearly"}};
const std::pair<GoogleCalendarStatus, const char*> kGoogleCalendarStatus[] = {
    {GoogleCalendarStatus::Disconnected, "disconnected"},
    {GoogleCalendarStatus::Connecting, "connecting"},
    {GoogleCalendarStatus::Connected, "connected"},
    {GoogleCalendarStatus::Error, "error"}};
const std::pair<AchievementCategory, const char*> kAchievementCategory[] = {
    {AchievementCategory::Timers, "timers"},
    {AchievementCategory::Tasks, "tasks"},
    {AchievementCategory::Devtools, "devtools"},
    {AchievementCategory::TimerUsage, "timerUsage"},
    {AchievementCategory::Coding, "coding"},
    {AchievementCategory::Notes, "notes"},
    {AchievementCategory::NoteCells, "noteCells"},
    {AchievementCategory::Games, "games"}};
const std::pair<NoteBlockType, const char*> kNoteBlockType[] = {
    {NoteBlockType::Markdown, "markdown"}, {NoteBlockType::Table, "table"}, {NoteBlockType::Image, "image"},
    {NoteBlockType::Pdf, "pdf"},           {NoteBlockType::Audio, "audio"}, {NoteBlockType::Drawing, "drawing"}};
const std::pair<NoteFileKind, const char*> kNoteFileKind[] = {
    {NoteFileKind::Image, "image"}, {NoteFileKind::Pdf, "pdf"}, {NoteFileKind::Audio, "audio"},
    {NoteFileKind::Other, "other"}};
const std::pair<AuthMode, const char*> kAuthMode[] = {{AuthMode::Guest, "guest"}, {AuthMode::Account, "account"}};
const std::pair<LeaderboardPeriod, const char*> kLeaderboardPeriod[] = {
    {LeaderboardPeriod::All, "all"}, {LeaderboardPeriod::Daily, "daily"}, {LeaderboardPeriod::Weekly, "weekly"}};

}  // namespace

#define SHIBA_ENUM_STRINGS(Type)                                                         \
  const char* toString(Type v) { return nameOf(k##Type, v); }                            \
  template <>                                                                            \
  std::optional<Type> fromString<Type>(std::string_view s) { return valueOf(k##Type, s); }

SHIBA_ENUM_STRINGS(WakaTimeImportStatus)
SHIBA_ENUM_STRINGS(StatsRangeKey)
SHIBA_ENUM_STRINGS(AppDetailRange)
SHIBA_ENUM_STRINGS(FontChoice)
SHIBA_ENUM_STRINGS(TaskPriority)
SHIBA_ENUM_STRINGS(TaskStatus)
SHIBA_ENUM_STRINGS(RecurrenceMode)
SHIBA_ENUM_STRINGS(RecurrenceCalendarMode)
SHIBA_ENUM_STRINGS(AlarmRepeat)
SHIBA_ENUM_STRINGS(CountdownTimerStatus)
SHIBA_ENUM_STRINGS(CalendarSource)
SHIBA_ENUM_STRINGS(CalendarRecurrenceFreq)
SHIBA_ENUM_STRINGS(GoogleCalendarStatus)
SHIBA_ENUM_STRINGS(AchievementCategory)
SHIBA_ENUM_STRINGS(NoteBlockType)
SHIBA_ENUM_STRINGS(NoteFileKind)
SHIBA_ENUM_STRINGS(AuthMode)
SHIBA_ENUM_STRINGS(LeaderboardPeriod)

#undef SHIBA_ENUM_STRINGS

}  // namespace shiba
