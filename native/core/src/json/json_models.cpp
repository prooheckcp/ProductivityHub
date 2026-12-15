#include "shiba/core/json_models.hpp"

#include <cmath>
#include <map>
#include <type_traits>

#include "infra/text_util.hpp"
#include "shiba/core/enums.hpp"
#include "shiba/core/ids.hpp"

namespace shiba {
namespace {

using json = nlohmann::json;
using ojson = nlohmann::ordered_json;

template <class T>
struct IsOpt : std::false_type {};
template <class T>
struct IsOpt<std::optional<T>> : std::true_type {};
template <class T>
struct IsVec : std::false_type {};
template <class T>
struct IsVec<std::vector<T>> : std::true_type {};
template <class T>
struct IsMap : std::false_type {};
template <class T>
struct IsMap<std::map<std::string, T>> : std::true_type {};

template <class J>
J jsNum(double v) {
  // Integral values within the exactly-representable range print like JS ints.
  if (std::isfinite(v) && std::floor(v) == v && std::fabs(v) < 9007199254740992.0) {
    return J(static_cast<int64_t>(v));
  }
  if (!std::isfinite(v)) return J(nullptr);  // JSON.stringify(NaN) === 'null'
  return J(v);
}

// ---- value <-> JSON -------------------------------------------------------------

template <class J, class T>
J toJ(const T& v) {
  if constexpr (std::is_same_v<T, std::string>) {
    return J(v);
  } else if constexpr (std::is_same_v<T, bool>) {
    return J(v);
  } else if constexpr (std::is_enum_v<T>) {
    return J(toString(v));
  } else if constexpr (std::is_integral_v<T>) {
    return J(static_cast<int64_t>(v));
  } else if constexpr (std::is_floating_point_v<T>) {
    return jsNum<J>(static_cast<double>(v));
  } else if constexpr (IsOpt<T>::value) {
    if (!v) return J(nullptr);
    return toJ<J>(*v);
  } else if constexpr (IsVec<T>::value) {
    J a = J::array();
    for (const auto& e : v) a.push_back(toJ<J>(e));
    return a;
  } else if constexpr (IsMap<T>::value) {
    J o = J::object();
    for (const auto& [k, e] : v) o[k] = toJ<J>(e);
    return o;
  } else {
    J out;
    to_json(out, v);
    return out;
  }
}

// Returns false (leaving `out` alone, except optionals which become nullopt) when
// the JSON value has the wrong type.
template <class J, class T>
bool fromJ(const J& n, T& out) {
  if constexpr (std::is_same_v<T, std::string>) {
    if (!n.is_string()) return false;
    out = n.template get<std::string>();
    return true;
  } else if constexpr (std::is_same_v<T, bool>) {
    if (!n.is_boolean()) return false;
    out = n.template get<bool>();
    return true;
  } else if constexpr (std::is_enum_v<T>) {
    if (!n.is_string()) return false;
    auto e = fromString<T>(n.template get_ref<const std::string&>());
    if (!e) return false;
    out = *e;
    return true;
  } else if constexpr (std::is_integral_v<T>) {
    if (n.is_number_integer()) {
      out = static_cast<T>(n.template get<int64_t>());
      return true;
    }
    if (n.is_number_float()) {
      const double d = n.template get<double>();
      if (!std::isfinite(d)) return false;
      out = static_cast<T>(std::llround(d));
      return true;
    }
    return false;
  } else if constexpr (std::is_floating_point_v<T>) {
    if (!n.is_number()) return false;
    out = n.template get<T>();
    return true;
  } else if constexpr (IsOpt<T>::value) {
    if (n.is_null()) {
      out.reset();
      return true;
    }
    typename T::value_type tmp{};
    if (fromJ(n, tmp)) {
      out = std::move(tmp);
      return true;
    }
    out.reset();
    return false;
  } else if constexpr (IsVec<T>::value) {
    if (!n.is_array()) return false;
    out.clear();
    for (const auto& e : n) {
      typename T::value_type tmp{};
      if (fromJ(e, tmp)) out.push_back(std::move(tmp));
    }
    return true;
  } else if constexpr (IsMap<T>::value) {
    if (!n.is_object()) return false;
    out.clear();
    for (auto it = n.begin(); it != n.end(); ++it) {
      typename T::mapped_type tmp{};
      if (fromJ(it.value(), tmp)) out[it.key()] = std::move(tmp);
    }
    return true;
  } else {
    if (!n.is_object()) return false;
    from_json(n, out);
    return true;
  }
}

template <class J, class T>
void putField(J& j, const char* key, const T& v) {
  j[key] = toJ<J>(v);
}

// For `key?: T` fields: left out when unset.
template <class J, class T>
void putOptional(J& j, const char* key, const std::optional<T>& v) {
  if (v) j[key] = toJ<J>(*v);
}

template <class J, class T>
void getField(const J& j, const char* key, T& out) {
  auto it = j.find(key);
  if (it == j.end()) return;
  fromJ(*it, out);
}

#define SJ_PUT(f) putField(j, #f, v.f);
#define SJ_GET(f) getField(j, #f, v.f);
#define SHIBA_JSON_FIELDS(Type, ...)                                                       \
  template <class J>                                                                       \
  void writeFields(J& j, const Type& v) {                                                  \
    NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(SJ_PUT, __VA_ARGS__))                         \
  }                                                                                        \
  template <class J>                                                                       \
  void readFields(const J& j, Type& v) {                                                   \
    NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(SJ_GET, __VA_ARGS__))                         \
  }

// ---- Field lists (order = src/shared/types.ts) ------------------------------------

SHIBA_JSON_FIELDS(Timer, id, name, description, imagePath, createdAt, updatedAt, accumulatedMs, runningSince,
                  lastResetAt)
SHIBA_JSON_FIELDS(TimerSession, id, timerId, timerName, startedAt, endedAt, durationMs)
SHIBA_JSON_FIELDS(TimerFormInput, name, description, imagePath)
SHIBA_JSON_FIELDS(AppUsageSession, id, appName, appPath, startedAt, endedAt, durationMs)
SHIBA_JSON_FIELDS(CodingSession, id, filePath, fileName, projectName, language, startedAt, endedAt, durationMs)
SHIBA_JSON_FIELDS(CodeStatsResult, totalMs, byLanguage, byProject, byProjectFile, importedMs)
SHIBA_JSON_FIELDS(ImportedCodingDay, date, language, ms)
SHIBA_JSON_FIELDS(LanguageMs, language, ms)
SHIBA_JSON_FIELDS(WakaTimeImportSummary, days, totalMs, skippedMs, cutoffDate, importedAt, topLanguages)
SHIBA_JSON_FIELDS(CodeTrackerCurrent, fileName, language, startedAt)
SHIBA_JSON_FIELDS(CodeTrackerStatus, port, current, lastHeartbeatAt)
SHIBA_JSON_FIELDS(StatsResult, range, timers, apps, appsAllTime, categories, categorySupport, availableCategories)
SHIBA_JSON_FIELDS(AppDetailQuery, appName, range)
SHIBA_JSON_FIELDS(TodoStatsEntry, key, label, count)
SHIBA_JSON_FIELDS(TodoStatsResult, totalCompleted, byProject)
SHIBA_JSON_FIELDS(AppDetailBucket, key, label, ms)
SHIBA_JSON_FIELDS(TimeDetail, totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle)
SHIBA_JSON_FIELDS(AppDetailResult, totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle, appName,
                  appPath, range)
SHIBA_JSON_FIELDS(TimerDetailResult, totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle, timerId,
                  name, range, deleted)
SHIBA_JSON_FIELDS(LanguageDetailResult, totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle,
                  language, range, byProject, importedMs)
SHIBA_JSON_FIELDS(AppSettings, backgroundGradient, font, textColor, launchAtLogin, showTimerOverlay, language,
                  overlayCorner, overlayDisplay)
SHIBA_JSON_FIELDS(Project, id, name, description, imagePath, sprintSizeDays, sprintStartDate, createdAt, updatedAt)
SHIBA_JSON_FIELDS(ProjectFormInput, name, description, imagePath, sprintSizeDays, sprintStartDate)
SHIBA_JSON_FIELDS(Category, id, projectId, name, order, createdAt, updatedAt)
SHIBA_JSON_FIELDS(CategoryFormInput, name)
SHIBA_JSON_FIELDS(Recurrence, mode, calendarMode, daysOfWeek, daysOfMonth)
SHIBA_JSON_FIELDS(TaskFormInput, name, description, images, priority, deadline, estimatedMs, sprintNumber,
                  linkedTimerId, timerTargetMs, recurrence)
SHIBA_JSON_FIELDS(Alarm, id, name, hour, minute, repeat, daysOfWeek, enabled, lastTriggeredAt, createdAt, updatedAt)
SHIBA_JSON_FIELDS(AlarmFormInput, name, hour, minute, repeat, daysOfWeek, enabled)
SHIBA_JSON_FIELDS(CountdownTimer, id, name, durationMs, remainingMs, status, endsAt, createdAt, updatedAt)
SHIBA_JSON_FIELDS(CountdownTimerFormInput, name, durationMs)
SHIBA_JSON_FIELDS(CalendarRecurrence, freq, interval, daysOfWeek, count, untilMs)
SHIBA_JSON_FIELDS(CalendarCollection, id, googleId, name, color, visible, readOnly, primary, source, order, createdAt,
                  updatedAt)
SHIBA_JSON_FIELDS(CalendarEvent, id, calendarId, source, googleEventId, recurringEventId, title, description,
                  location, allDay, startMs, endMs, recurrence, reminderMinutes, color, taskIds, pendingSync,
                  googleUpdatedAt, firedReminders, createdAt, updatedAt)
SHIBA_JSON_FIELDS(CalendarEventFormInput, calendarId, title, description, location, allDay, startMs, endMs,
                  recurrence, reminderMinutes, color, taskIds)
SHIBA_JSON_FIELDS(CalendarReminder, eventId, title, detail, startMs, minutesBefore)
SHIBA_JSON_FIELDS(GoogleCalendarState, status, account, lastSyncedAt, syncingSince, message, configured,
                  customCredentials)
SHIBA_JSON_FIELDS(AchievementDef, id, category, threshold, title, description)
SHIBA_JSON_FIELDS(AchievementProgress, timersCreated, tasksCompleted, devToolsMs, timerUsageMs, codingMs,
                  notesCreated, noteCellsCreated, gamingMs, unlocked)
SHIBA_JSON_FIELDS(AchievementSummary, id, title, description, category, threshold, current, progress, unlockedAt)
SHIBA_JSON_FIELDS(RecentProjectLink, projectId, projectName, taskName, completedAt)
SHIBA_JSON_FIELDS(RecentNoteLink, id, title, updatedAt)
SHIBA_JSON_FIELDS(HomeSummary, timerMsToday, appMsToday, tasksCompletedToday, recentTimers, recentProject,
                  recentNotes, recentAchievements, closeAchievements)
SHIBA_JSON_FIELDS(DrawingStroke, color, size, points)
SHIBA_JSON_FIELDS(NoteGroup, id, name, color, order, createdAt, updatedAt)
SHIBA_JSON_FIELDS(NoteFormInput, title, color, groupId, blocks)
SHIBA_JSON_FIELDS(NoteGroupFormInput, name, color)
SHIBA_JSON_FIELDS(NoteFile, id, name, path, kind, groupId, parentNoteId, order, createdAt, updatedAt)
SHIBA_JSON_FIELDS(NoteFileFormInput, name, path, kind, groupId, parentNoteId)
SHIBA_JSON_FIELDS(AuthState, mode, userId, skipLogin, guestDataClaimedBy)
SHIBA_JSON_FIELDS(Profile, id, username, avatarUrl, country, onboardedAt)
SHIBA_JSON_FIELDS(LeaderboardEntry, userId, username, avatarUrl, country, ms, rank)
SHIBA_JSON_FIELDS(DataBundle, exportedAt, settings, timers, timerSessions, appUsageSessions, projects, categories,
                  tasks, achievements, alarms, countdownTimers, codingSessions, importedCodingDays, notes, noteGroups,
                  noteFiles, calendars, calendarEvents)

// ---- Hand-written: optional (`?:`) fields, tagged unions, legacy shapes ------------

template <class J>
void writeFields(J& j, const CodeStatsEntry& v) {
  putField(j, "key", v.key);
  putField(j, "label", v.label);
  putField(j, "ms", v.ms);
  putOptional(j, "language", v.language);
}
template <class J>
void readFields(const J& j, CodeStatsEntry& v) {
  getField(j, "key", v.key);
  getField(j, "label", v.label);
  getField(j, "ms", v.ms);
  getField(j, "language", v.language);
}

template <class J>
void writeFields(J& j, const StatsEntry& v) {
  putField(j, "key", v.key);
  putField(j, "label", v.label);
  putField(j, "ms", v.ms);
  putOptional(j, "appPath", v.appPath);
  putOptional(j, "category", v.category);
}
template <class J>
void readFields(const J& j, StatsEntry& v) {
  getField(j, "key", v.key);
  getField(j, "label", v.label);
  getField(j, "ms", v.ms);
  getField(j, "appPath", v.appPath);
  getField(j, "category", v.category);
}

template <class J>
void writeFields(J& j, const StatsQuery& v) {
  putField(j, "range", v.range);
  putOptional(j, "startMs", v.startMs);
  putOptional(j, "endMs", v.endMs);
  putOptional(j, "category", v.category);
}
template <class J>
void readFields(const J& j, StatsQuery& v) {
  getField(j, "range", v.range);
  getField(j, "startMs", v.startMs);
  getField(j, "endMs", v.endMs);
  getField(j, "category", v.category);
}

// WakaTimeImportState is a tagged union on `status`.
template <class J>
void writeFields(J& j, const WakaTimeImportState& v) {
  putField(j, "status", v.status);
  switch (v.status) {
    case WakaTimeImportStatus::Idle:
      break;
    case WakaTimeImportStatus::Pending:
      putField(j, "dumpId", v.dumpId);
      putField(j, "startedAt", v.startedAt);
      putField(j, "percent", v.percent);
      break;
    case WakaTimeImportStatus::Done:
      if (v.summary) putField(j, "summary", *v.summary);
      else j["summary"] = nullptr;
      break;
    case WakaTimeImportStatus::Error:
      putField(j, "message", v.message);
      break;
  }
}
template <class J>
void readFields(const J& j, WakaTimeImportState& v) {
  getField(j, "status", v.status);
  getField(j, "dumpId", v.dumpId);
  getField(j, "startedAt", v.startedAt);
  getField(j, "percent", v.percent);
  getField(j, "summary", v.summary);
  getField(j, "message", v.message);
}

// NoteBlock is a tagged union on `type`; only the variant's own fields are written.
template <class J>
void writeFields(J& j, const NoteBlock& v) {
  putField(j, "id", v.id);
  putField(j, "type", v.type);
  switch (v.type) {
    case NoteBlockType::Markdown:
      putField(j, "text", v.text);
      break;
    case NoteBlockType::Table:
      putField(j, "rows", v.rows);
      break;
    case NoteBlockType::Image:
      putField(j, "path", v.path);
      break;
    case NoteBlockType::Pdf:
    case NoteBlockType::Audio:
      putField(j, "name", v.name);
      putField(j, "path", v.path);
      break;
    case NoteBlockType::Drawing:
      putField(j, "strokes", v.strokes);
      putField(j, "height", v.height);
      break;
  }
}
template <class J>
void readFields(const J& j, NoteBlock& v) {
  getField(j, "id", v.id);
  getField(j, "type", v.type);
  getField(j, "text", v.text);
  getField(j, "rows", v.rows);
  getField(j, "path", v.path);
  getField(j, "name", v.name);
  getField(j, "strokes", v.strokes);
  getField(j, "height", v.height);
}

// Task: store/todo.ts normalizeTask. Pre-status saves carried
// `completed: boolean` and `completedAt: number | null`.
template <class J>
void writeFields(J& j, const Task& v) {
  putField(j, "id", v.id);
  putField(j, "categoryId", v.categoryId);
  putField(j, "parentTaskId", v.parentTaskId);
  putField(j, "name", v.name);
  putField(j, "description", v.description);
  putField(j, "images", v.images);
  putField(j, "priority", v.priority);
  putField(j, "status", v.status);
  putField(j, "statusChangedAt", v.statusChangedAt);
  putField(j, "deadline", v.deadline);
  putField(j, "estimatedMs", v.estimatedMs);
  putField(j, "accumulatedMs", v.accumulatedMs);
  putField(j, "runningSince", v.runningSince);
  putField(j, "deadlineNotifiedAt", v.deadlineNotifiedAt);
  putField(j, "sprintNumber", v.sprintNumber);
  putField(j, "linkedTimerId", v.linkedTimerId);
  putField(j, "timerTargetMs", v.timerTargetMs);
  putField(j, "recurrence", v.recurrence);
  putField(j, "completionCount", v.completionCount);
  putField(j, "lastCompletedAt", v.lastCompletedAt);
  putField(j, "nextDueAt", v.nextDueAt);
  putField(j, "order", v.order);
  putField(j, "createdAt", v.createdAt);
  putField(j, "updatedAt", v.updatedAt);
}
template <class J>
void readFields(const J& j, Task& v) {
  getField(j, "id", v.id);
  getField(j, "categoryId", v.categoryId);
  getField(j, "parentTaskId", v.parentTaskId);
  getField(j, "name", v.name);
  getField(j, "description", v.description);
  getField(j, "images", v.images);
  getField(j, "priority", v.priority);
  getField(j, "statusChangedAt", v.statusChangedAt);
  getField(j, "deadline", v.deadline);
  getField(j, "estimatedMs", v.estimatedMs);
  getField(j, "accumulatedMs", v.accumulatedMs);
  getField(j, "runningSince", v.runningSince);
  getField(j, "deadlineNotifiedAt", v.deadlineNotifiedAt);
  getField(j, "sprintNumber", v.sprintNumber);
  getField(j, "linkedTimerId", v.linkedTimerId);
  getField(j, "timerTargetMs", v.timerTargetMs);
  getField(j, "recurrence", v.recurrence);
  getField(j, "completionCount", v.completionCount);
  getField(j, "lastCompletedAt", v.lastCompletedAt);
  getField(j, "nextDueAt", v.nextDueAt);
  getField(j, "order", v.order);
  getField(j, "createdAt", v.createdAt);
  getField(j, "updatedAt", v.updatedAt);

  // status: task.status ?? (legacy.completed ? 'finished' : 'todo')
  auto status = j.find("status");
  if (status != j.end() && !status->is_null()) {
    fromJ(*status, v.status);
  } else {
    auto completed = j.find("completed");
    const bool wasCompleted = completed != j.end() && completed->is_boolean() && completed->template get<bool>();
    v.status = wasCompleted ? TaskStatus::Finished : TaskStatus::Todo;
  }
  // statusChangedAt: task.statusChangedAt ?? legacy.completedAt ?? null
  if (!v.statusChangedAt) getField(j, "completedAt", v.statusChangedAt);
}

// Note: store/notes.ts normalizeNote. Notes saved before the block model were
// { content, images, pdfs }.
template <class J>
void writeFields(J& j, const Note& v) {
  putField(j, "id", v.id);
  putField(j, "title", v.title);
  putField(j, "color", v.color);
  putField(j, "groupId", v.groupId);
  putField(j, "order", v.order);
  putField(j, "blocks", v.blocks);
  putField(j, "createdAt", v.createdAt);
  putField(j, "updatedAt", v.updatedAt);
}
template <class J>
void readFields(const J& j, Note& v) {
  getField(j, "id", v.id);
  getField(j, "title", v.title);
  getField(j, "color", v.color);
  getField(j, "groupId", v.groupId);
  getField(j, "order", v.order);
  getField(j, "createdAt", v.createdAt);
  getField(j, "updatedAt", v.updatedAt);
  auto blocks = j.find("blocks");
  if (blocks != j.end() && blocks->is_array()) {
    fromJ(*blocks, v.blocks);
    return;
  }
  std::string content;
  getField(j, "content", content);
  v.blocks = core::contentToBlocks(content);
  std::vector<std::string> images;
  getField(j, "images", images);
  for (const auto& img : images) {
    NoteBlock b;
    b.id = core::newId();
    b.type = NoteBlockType::Image;
    b.path = img;
    v.blocks.push_back(std::move(b));
  }
  auto pdfs = j.find("pdfs");
  if (pdfs != j.end() && pdfs->is_array()) {
    for (const auto& pdf : *pdfs) {
      NoteBlock b;
      b.id = core::newId();
      b.type = NoteBlockType::Pdf;
      if (pdf.is_object()) {
        getField(pdf, "name", b.name);
        getField(pdf, "path", b.path);
      }
      v.blocks.push_back(std::move(b));
    }
  }
}

}  // namespace

// ---- Public entry points ------------------------------------------------------------

#define SHIBA_JSON_PUBLIC(Type)                                                            \
  void to_json(nlohmann::json& j, const Type& v) {                                         \
    j = nlohmann::json::object();                                                          \
    writeFields(j, v);                                                                     \
  }                                                                                        \
  void to_json(nlohmann::ordered_json& j, const Type& v) {                                 \
    j = nlohmann::ordered_json::object();                                                  \
    writeFields(j, v);                                                                     \
  }                                                                                        \
  void from_json(const nlohmann::json& j, Type& v) {                                       \
    v = Type{};                                                                            \
    if (j.is_object()) readFields(j, v);                                                   \
  }                                                                                        \
  void from_json(const nlohmann::ordered_json& j, Type& v) {                               \
    v = Type{};                                                                            \
    if (j.is_object()) readFields(j, v);                                                   \
  }

SHIBA_JSON_PUBLIC(Timer)
SHIBA_JSON_PUBLIC(TimerSession)
SHIBA_JSON_PUBLIC(TimerFormInput)
SHIBA_JSON_PUBLIC(AppUsageSession)
SHIBA_JSON_PUBLIC(CodingSession)
SHIBA_JSON_PUBLIC(CodeStatsEntry)
SHIBA_JSON_PUBLIC(CodeStatsResult)
SHIBA_JSON_PUBLIC(ImportedCodingDay)
SHIBA_JSON_PUBLIC(LanguageMs)
SHIBA_JSON_PUBLIC(WakaTimeImportSummary)
SHIBA_JSON_PUBLIC(WakaTimeImportState)
SHIBA_JSON_PUBLIC(CodeTrackerCurrent)
SHIBA_JSON_PUBLIC(CodeTrackerStatus)
SHIBA_JSON_PUBLIC(StatsEntry)
SHIBA_JSON_PUBLIC(StatsQuery)
SHIBA_JSON_PUBLIC(StatsResult)
SHIBA_JSON_PUBLIC(AppDetailQuery)
SHIBA_JSON_PUBLIC(TodoStatsEntry)
SHIBA_JSON_PUBLIC(TodoStatsResult)
SHIBA_JSON_PUBLIC(AppDetailBucket)
SHIBA_JSON_PUBLIC(TimeDetail)
SHIBA_JSON_PUBLIC(AppDetailResult)
SHIBA_JSON_PUBLIC(TimerDetailResult)
SHIBA_JSON_PUBLIC(LanguageDetailResult)
SHIBA_JSON_PUBLIC(AppSettings)
SHIBA_JSON_PUBLIC(Project)
SHIBA_JSON_PUBLIC(ProjectFormInput)
SHIBA_JSON_PUBLIC(Category)
SHIBA_JSON_PUBLIC(CategoryFormInput)
SHIBA_JSON_PUBLIC(Recurrence)
SHIBA_JSON_PUBLIC(Task)
SHIBA_JSON_PUBLIC(TaskFormInput)
SHIBA_JSON_PUBLIC(Alarm)
SHIBA_JSON_PUBLIC(AlarmFormInput)
SHIBA_JSON_PUBLIC(CountdownTimer)
SHIBA_JSON_PUBLIC(CountdownTimerFormInput)
SHIBA_JSON_PUBLIC(CalendarRecurrence)
SHIBA_JSON_PUBLIC(CalendarCollection)
SHIBA_JSON_PUBLIC(CalendarEvent)
SHIBA_JSON_PUBLIC(CalendarEventFormInput)
SHIBA_JSON_PUBLIC(CalendarReminder)
SHIBA_JSON_PUBLIC(GoogleCalendarState)
SHIBA_JSON_PUBLIC(AchievementDef)
SHIBA_JSON_PUBLIC(AchievementProgress)
SHIBA_JSON_PUBLIC(AchievementSummary)
SHIBA_JSON_PUBLIC(RecentProjectLink)
SHIBA_JSON_PUBLIC(RecentNoteLink)
SHIBA_JSON_PUBLIC(HomeSummary)
SHIBA_JSON_PUBLIC(DrawingStroke)
SHIBA_JSON_PUBLIC(NoteBlock)
SHIBA_JSON_PUBLIC(NoteGroup)
SHIBA_JSON_PUBLIC(Note)
SHIBA_JSON_PUBLIC(NoteFormInput)
SHIBA_JSON_PUBLIC(NoteGroupFormInput)
SHIBA_JSON_PUBLIC(NoteFile)
SHIBA_JSON_PUBLIC(NoteFileFormInput)
SHIBA_JSON_PUBLIC(AuthState)
SHIBA_JSON_PUBLIC(Profile)
SHIBA_JSON_PUBLIC(LeaderboardEntry)
SHIBA_JSON_PUBLIC(DataBundle)

#undef SHIBA_JSON_PUBLIC
#undef SHIBA_JSON_FIELDS
#undef SJ_PUT
#undef SJ_GET

namespace core {

std::string dumpLikeJs(const nlohmann::ordered_json& value) {
  return value.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

std::string dumpLikeJs(const nlohmann::json& value) {
  return value.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::optional<nlohmann::json> parseJson(const std::string& text, std::string* error) {
  try {
    return nlohmann::json::parse(text);
  } catch (const std::exception& e) {
    if (error) *error = e.what();
    return std::nullopt;
  }
}

std::vector<NoteBlock> contentToBlocks(const std::string& content) {
  // content.split(/\n\s*\n/).map(trim).filter(nonEmpty)
  std::vector<std::string> chunks;
  size_t start = 0;
  size_t i = 0;
  while (i < content.size()) {
    if (content[i] == '\n') {
      // Greedy \s* then backtrack to the last newline inside the run.
      size_t j = i + 1;
      size_t lastNewline = std::string::npos;
      while (j < content.size()) {
        const size_t n = text::jsWhitespaceLen(content, j);
        if (n == 0) break;
        if (content[j] == '\n') lastNewline = j;
        j += n;
      }
      if (lastNewline != std::string::npos) {
        chunks.push_back(content.substr(start, i - start));
        start = lastNewline + 1;
        i = start;
        continue;
      }
    }
    ++i;
  }
  chunks.push_back(content.substr(start));
  std::vector<NoteBlock> blocks;
  for (const auto& chunk : chunks) {
    std::string trimmed = text::jsTrim(chunk);
    if (trimmed.empty()) continue;
    NoteBlock b;
    b.id = newId();
    b.type = NoteBlockType::Markdown;
    b.text = std::move(trimmed);
    blocks.push_back(std::move(b));
  }
  return blocks;
}

std::vector<Note> notesFromJson(const nlohmann::json& array) {
  std::vector<Note> notes;
  if (!array.is_array()) return notes;
  notes.reserve(array.size());
  int index = 0;
  for (const auto& item : array) {
    Note note = item.get<Note>();
    // order: typeof note.order === 'number' ? note.order : index
    if (!item.is_object() || !item.contains("order") || !item["order"].is_number()) note.order = index;
    notes.push_back(std::move(note));
    ++index;
  }
  return notes;
}

nlohmann::json jsNumber(double v) { return jsNum<nlohmann::json>(v); }

}  // namespace core
}  // namespace shiba
