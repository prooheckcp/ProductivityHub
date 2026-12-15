// Data model shared by every module. Mirrors src/shared/types.ts field for field
// (same names, same meaning), so JSON import/export and the Supabase bundle map
// one-to-one. Timestamps are milliseconds since the Unix epoch, like Date.now().
// Nullable TypeScript fields are std::optional. String-union types are enums;
// their string forms (identical to the TypeScript literals) come from enums.hpp.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace shiba {

using Id = std::string;
using TimeMs = int64_t;
template <class T>
using Opt = std::optional<T>;

// ---- Timers ------------------------------------------------------------------

struct Timer {
  Id id;
  std::string name;
  std::string description;
  Opt<std::string> imagePath;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
  int64_t accumulatedMs = 0;
  Opt<TimeMs> runningSince;
  Opt<TimeMs> lastResetAt;
};

struct TimerSession {
  Id id;
  Id timerId;
  std::string timerName;
  TimeMs startedAt = 0;
  TimeMs endedAt = 0;
  int64_t durationMs = 0;
};

struct TimerFormInput {
  std::string name;
  std::string description;
  Opt<std::string> imagePath;
};

// ---- Tracked activity ----------------------------------------------------------

struct AppUsageSession {
  Id id;
  std::string appName;
  Opt<std::string> appPath;
  TimeMs startedAt = 0;
  TimeMs endedAt = 0;
  int64_t durationMs = 0;
};

struct CodingSession {
  Id id;
  std::string filePath;
  std::string fileName;
  Opt<std::string> projectName;
  std::string language;
  TimeMs startedAt = 0;
  TimeMs endedAt = 0;
  int64_t durationMs = 0;
};

struct CodeStatsEntry {
  std::string key;
  std::string label;
  int64_t ms = 0;
  Opt<std::string> language;  // only on per-project file breakdown entries
};

struct CodeStatsResult {
  int64_t totalMs = 0;
  std::vector<CodeStatsEntry> byLanguage;
  std::vector<CodeStatsEntry> byProject;
  std::map<std::string, std::vector<CodeStatsEntry>> byProjectFile;
  int64_t importedMs = 0;
};

// WakaTime history, day granularity.
struct ImportedCodingDay {
  std::string date;  // 'YYYY-MM-DD'
  std::string language;
  int64_t ms = 0;
};

struct LanguageMs {
  std::string language;
  int64_t ms = 0;
};

struct WakaTimeImportSummary {
  int days = 0;
  int64_t totalMs = 0;
  int64_t skippedMs = 0;
  std::string cutoffDate;
  TimeMs importedAt = 0;
  std::vector<LanguageMs> topLanguages;
};

enum class WakaTimeImportStatus { Idle, Pending, Done, Error };

struct WakaTimeImportState {
  WakaTimeImportStatus status = WakaTimeImportStatus::Idle;
  // Pending
  Opt<std::string> dumpId;
  TimeMs startedAt = 0;
  double percent = 0;
  // Done
  Opt<WakaTimeImportSummary> summary;
  // Error
  std::string message;
};

struct CodeTrackerCurrent {
  std::string fileName;
  std::string language;
  TimeMs startedAt = 0;
};

struct CodeTrackerStatus {
  int port = 0;
  Opt<CodeTrackerCurrent> current;
  Opt<TimeMs> lastHeartbeatAt;
};

// ---- Stats ---------------------------------------------------------------------

enum class StatsRangeKey { Day1, Day7, Day30, All, Custom };  // '1d' '7d' '30d' 'all' 'custom'

struct StatsEntry {
  std::string key;
  std::string label;
  int64_t ms = 0;
  Opt<std::string> appPath;
  Opt<std::string> category;
};

struct StatsQuery {
  StatsRangeKey range = StatsRangeKey::Day7;
  Opt<TimeMs> startMs;
  Opt<TimeMs> endMs;
  Opt<std::string> category;
};

struct StatsResult {
  StatsRangeKey range = StatsRangeKey::Day7;
  std::vector<StatsEntry> timers;
  std::vector<StatsEntry> apps;
  std::vector<StatsEntry> appsAllTime;
  std::vector<StatsEntry> categories;
  bool categorySupport = false;
  std::vector<std::string> availableCategories;
};

enum class AppDetailRange { Today, Week, Month, Year, All };

struct AppDetailQuery {
  std::string appName;
  AppDetailRange range = AppDetailRange::Week;
};

struct TodoStatsEntry {
  std::string key;
  std::string label;
  int count = 0;
};

struct TodoStatsResult {
  int totalCompleted = 0;
  std::vector<TodoStatsEntry> byProject;
};

struct AppDetailBucket {
  std::string key;
  std::string label;
  int64_t ms = 0;
};

// Shared by the app, timer and language detail views (main/intervalDetail.ts).
struct TimeDetail {
  int64_t totalMs = 0;
  int64_t windowMs = 0;
  double averageMs = 0;  // TS number (fractional), main/intervalDetail.ts
  std::string averageUnit;  // 'hour' | 'day' | 'month'
  std::vector<AppDetailBucket> breakdown;
  std::string breakdownTitle;
};

struct AppDetailResult : TimeDetail {
  std::string appName;
  Opt<std::string> appPath;
  AppDetailRange range = AppDetailRange::Week;
};

struct TimerDetailResult : TimeDetail {
  Id timerId;
  std::string name;
  AppDetailRange range = AppDetailRange::Week;
  bool deleted = false;
};

struct LanguageDetailResult : TimeDetail {
  std::string language;
  AppDetailRange range = AppDetailRange::Week;
  std::vector<CodeStatsEntry> byProject;
  int64_t importedMs = 0;
};

// ---- Settings ------------------------------------------------------------------

enum class FontChoice { System, Serif, Rounded, Mono, Comic, Arial };

struct AppSettings {
  std::string backgroundGradient = "indigo";
  FontChoice font = FontChoice::System;
  Opt<std::string> textColor;
  bool launchAtLogin = false;
  bool showTimerOverlay = true;
  Opt<std::string> language;  // 'en' 'ja' 'zh' 'pt' 'es'; nullopt = follow system
  // Where the desktop overlay sits: "top-left" "top-right" "bottom-left"
  // "bottom-right", on the screen named overlayDisplay ("" = the main screen).
  std::string overlayCorner = "bottom-right";
  std::string overlayDisplay;
};

// ---- To-Do ---------------------------------------------------------------------

struct Project {
  Id id;
  std::string name;
  std::string description;
  Opt<std::string> imagePath;
  Opt<int> sprintSizeDays;
  Opt<TimeMs> sprintStartDate;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct ProjectFormInput {
  std::string name;
  std::string description;
  Opt<std::string> imagePath;
  Opt<int> sprintSizeDays;
  Opt<TimeMs> sprintStartDate;
};

struct Category {
  Id id;
  Id projectId;
  std::string name;
  int order = 0;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct CategoryFormInput {
  std::string name;
};

enum class TaskPriority { Low, Medium, High, Urgent };
enum class TaskStatus { Todo, InProgress, UnderReview, Finished };  // 'todo' 'in_progress' 'under_review' 'finished'
enum class RecurrenceMode { Daily, Weekly, Biweekly, Monthly, Custom };
enum class RecurrenceCalendarMode { Week, Month };

struct Recurrence {
  RecurrenceMode mode = RecurrenceMode::Daily;
  RecurrenceCalendarMode calendarMode = RecurrenceCalendarMode::Week;
  std::vector<int> daysOfWeek;   // 0=Sun..6=Sat
  std::vector<int> daysOfMonth;  // 1..31
};

struct Task {
  Id id;
  Id categoryId;
  Opt<Id> parentTaskId;
  std::string name;
  std::string description;
  std::vector<std::string> images;
  TaskPriority priority = TaskPriority::Medium;
  TaskStatus status = TaskStatus::Todo;
  Opt<TimeMs> statusChangedAt;
  Opt<TimeMs> deadline;
  Opt<int64_t> estimatedMs;
  int64_t accumulatedMs = 0;
  Opt<TimeMs> runningSince;
  Opt<TimeMs> deadlineNotifiedAt;
  Opt<int> sprintNumber;
  Opt<Id> linkedTimerId;
  Opt<int64_t> timerTargetMs;
  Opt<Recurrence> recurrence;
  int completionCount = 0;
  Opt<TimeMs> lastCompletedAt;
  Opt<TimeMs> nextDueAt;
  int order = 0;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct TaskFormInput {
  std::string name;
  std::string description;
  std::vector<std::string> images;
  TaskPriority priority = TaskPriority::Medium;
  Opt<TimeMs> deadline;
  Opt<int64_t> estimatedMs;
  Opt<int> sprintNumber;
  Opt<Id> linkedTimerId;
  Opt<int64_t> timerTargetMs;
  Opt<Recurrence> recurrence;
};

// ---- Alarms & countdown timers ---------------------------------------------------

enum class AlarmRepeat { Once, Weekly };

struct Alarm {
  Id id;
  std::string name;
  int hour = 0;
  int minute = 0;
  AlarmRepeat repeat = AlarmRepeat::Once;
  std::vector<int> daysOfWeek;
  bool enabled = true;
  Opt<TimeMs> lastTriggeredAt;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct AlarmFormInput {
  std::string name;
  int hour = 0;
  int minute = 0;
  AlarmRepeat repeat = AlarmRepeat::Once;
  std::vector<int> daysOfWeek;
  bool enabled = true;
};

enum class CountdownTimerStatus { Idle, Running, Paused, Finished };

struct CountdownTimer {
  Id id;
  std::string name;
  int64_t durationMs = 0;
  int64_t remainingMs = 0;
  CountdownTimerStatus status = CountdownTimerStatus::Idle;
  Opt<TimeMs> endsAt;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct CountdownTimerFormInput {
  std::string name;
  int64_t durationMs = 0;
};

// ---- Calendar ------------------------------------------------------------------

enum class CalendarSource { Local, Google };
enum class CalendarRecurrenceFreq { Daily, Weekly, Monthly, Yearly };

struct CalendarRecurrence {
  CalendarRecurrenceFreq freq = CalendarRecurrenceFreq::Weekly;
  int interval = 1;
  std::vector<int> daysOfWeek;
  int count = 0;  // 0 = no count limit
  Opt<TimeMs> untilMs;
};

struct CalendarCollection {
  Id id;
  Opt<std::string> googleId;
  std::string name;
  std::string color;
  bool visible = true;
  bool readOnly = false;
  bool primary = false;
  CalendarSource source = CalendarSource::Local;
  int order = 0;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct CalendarEvent {
  Id id;
  Id calendarId;
  CalendarSource source = CalendarSource::Local;
  Opt<std::string> googleEventId;
  Opt<std::string> recurringEventId;
  std::string title;
  std::string description;
  std::string location;
  bool allDay = false;
  TimeMs startMs = 0;
  TimeMs endMs = 0;  // exclusive; all-day: local midnight after the last day
  Opt<CalendarRecurrence> recurrence;
  std::vector<int> reminderMinutes;
  Opt<std::string> color;
  std::vector<Id> taskIds;
  bool pendingSync = false;
  Opt<TimeMs> googleUpdatedAt;
  std::vector<std::string> firedReminders;  // "<occurrenceStartMs>:<minutesBefore>"
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct CalendarEventFormInput {
  Id calendarId;
  std::string title;
  std::string description;
  std::string location;
  bool allDay = false;
  TimeMs startMs = 0;
  TimeMs endMs = 0;
  Opt<CalendarRecurrence> recurrence;
  std::vector<int> reminderMinutes;
  Opt<std::string> color;
  std::vector<Id> taskIds;
};

struct CalendarReminder {
  Id eventId;
  std::string title;
  std::string detail;
  TimeMs startMs = 0;
  int minutesBefore = 0;
};

enum class GoogleCalendarStatus { Disconnected, Connecting, Connected, Error };

struct GoogleCalendarState {
  GoogleCalendarStatus status = GoogleCalendarStatus::Disconnected;
  Opt<std::string> account;
  Opt<TimeMs> lastSyncedAt;
  Opt<TimeMs> syncingSince;
  Opt<std::string> message;
  bool configured = false;
  bool customCredentials = false;
};

// ---- Achievements ----------------------------------------------------------------

enum class AchievementCategory { Timers, Tasks, Devtools, TimerUsage, Coding, Notes, NoteCells, Games };

struct AchievementDef {
  std::string id;
  AchievementCategory category = AchievementCategory::Timers;
  int64_t threshold = 0;
  std::string title;
  std::string description;
};

struct AchievementProgress {
  int64_t timersCreated = 0;
  int64_t tasksCompleted = 0;
  int64_t devToolsMs = 0;
  int64_t timerUsageMs = 0;
  int64_t codingMs = 0;
  int64_t notesCreated = 0;
  int64_t noteCellsCreated = 0;
  int64_t gamingMs = 0;
  std::map<std::string, TimeMs> unlocked;  // achievement id -> unlocked at
};

struct AchievementSummary {
  std::string id;
  std::string title;
  std::string description;
  AchievementCategory category = AchievementCategory::Timers;
  int64_t threshold = 0;
  int64_t current = 0;
  double progress = 0;  // 0..1
  Opt<TimeMs> unlockedAt;
};

// ---- Home ------------------------------------------------------------------------

struct RecentProjectLink {
  Id projectId;
  std::string projectName;
  std::string taskName;
  TimeMs completedAt = 0;
};

struct RecentNoteLink {
  Id id;
  std::string title;
  TimeMs updatedAt = 0;
};

struct HomeSummary {
  int64_t timerMsToday = 0;
  int64_t appMsToday = 0;
  int tasksCompletedToday = 0;
  std::vector<Timer> recentTimers;
  Opt<RecentProjectLink> recentProject;
  std::vector<RecentNoteLink> recentNotes;
  std::vector<AchievementSummary> recentAchievements;
  std::vector<AchievementSummary> closeAchievements;
};

// ---- Notes -----------------------------------------------------------------------

struct DrawingStroke {
  std::string color;
  double size = 2;
  std::vector<double> points;  // flattened x,y pairs
};

enum class NoteBlockType { Markdown, Table, Image, Pdf, Audio, Drawing };

// TypeScript models this as a tagged union; here one struct carries every
// variant's fields and `type` says which are meaningful.
struct NoteBlock {
  Id id;
  NoteBlockType type = NoteBlockType::Markdown;
  std::string text;                           // markdown
  std::vector<std::vector<std::string>> rows; // table; rows[0] is the header
  std::string path;                           // image, pdf, audio
  std::string name;                           // pdf, audio
  std::vector<DrawingStroke> strokes;         // drawing
  double height = 240;                        // drawing
};

struct NoteGroup {
  Id id;
  std::string name;
  Opt<std::string> color;
  int order = 0;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct Note {
  Id id;
  std::string title;
  Opt<std::string> color;
  Opt<Id> groupId;  // nullopt = ungrouped
  int order = 0;
  std::vector<NoteBlock> blocks;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct NoteFormInput {
  std::string title;
  Opt<std::string> color;
  Opt<Id> groupId;
  std::vector<NoteBlock> blocks;
};

struct NoteGroupFormInput {
  std::string name;
  Opt<std::string> color;
};

enum class NoteFileKind { Image, Pdf, Audio, Other };

struct NoteFile {
  Id id;
  std::string name;
  std::string path;
  NoteFileKind kind = NoteFileKind::Other;
  Opt<Id> groupId;
  Opt<Id> parentNoteId;
  int order = 0;
  TimeMs createdAt = 0;
  TimeMs updatedAt = 0;
};

struct NoteFileFormInput {
  std::string name;
  std::string path;
  NoteFileKind kind = NoteFileKind::Other;
  Opt<Id> groupId;
  Opt<Id> parentNoteId;
};

// ---- Auth / identity -------------------------------------------------------------

enum class AuthMode { Guest, Account };

struct AuthState {
  AuthMode mode = AuthMode::Guest;
  Opt<std::string> userId;
  bool skipLogin = false;
  Opt<std::string> guestDataClaimedBy;
};

struct Profile {
  std::string id;
  Opt<std::string> username;
  Opt<std::string> avatarUrl;
  Opt<std::string> country;
  Opt<std::string> onboardedAt;  // ISO timestamp
};

// ---- Leaderboards ----------------------------------------------------------------

enum class LeaderboardPeriod { All, Daily, Weekly };

struct LeaderboardEntry {
  std::string userId;
  Opt<std::string> username;
  Opt<std::string> avatarUrl;
  Opt<std::string> country;
  int64_t ms = 0;
  int rank = 0;
};

// ---- Export / import / cloud backup ----------------------------------------------

struct DataBundle {
  TimeMs exportedAt = 0;
  AppSettings settings;
  std::vector<Timer> timers;
  std::vector<TimerSession> timerSessions;
  std::vector<AppUsageSession> appUsageSessions;
  std::vector<Project> projects;
  std::vector<Category> categories;
  std::vector<Task> tasks;
  AchievementProgress achievements;
  std::vector<Alarm> alarms;
  std::vector<CountdownTimer> countdownTimers;
  std::vector<CodingSession> codingSessions;
  std::vector<ImportedCodingDay> importedCodingDays;
  std::vector<Note> notes;
  std::vector<NoteGroup> noteGroups;
  std::vector<NoteFile> noteFiles;
  std::vector<CalendarCollection> calendars;
  std::vector<CalendarEvent> calendarEvents;
};

}  // namespace shiba
