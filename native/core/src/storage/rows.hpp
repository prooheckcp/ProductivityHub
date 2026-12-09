// Row mapping between models and tables, plus generic CRUD helpers used by the
// stores and the importer. Private to core. All functions must be called with
// the database lock held (inside Database::transaction / read) and throw DbError.
#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/database.hpp"
#include "shiba/core/enums.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core::rows {

// ---- JSON text columns --------------------------------------------------------------

template <class T>
std::string toJsonText(const T& v) {
  nlohmann::ordered_json j = v;
  return j.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

template <class T>
T fromJsonText(const std::string& text, T fallback = T{}) {
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded()) return fallback;
  try {
    return j.template get<T>();
  } catch (const std::exception&) {
    return fallback;
  }
}

template <class E>
E enumOr(const std::string& s, E fallback) {
  auto v = fromString<E>(s);
  return v ? *v : fallback;
}

// ---- Table descriptions -----------------------------------------------------------------
// `columns` lists the mapped columns in bind/read order; the first is the key
// used by findById/update/deleteById (`id` for every entity table).

template <class T>
struct Table;

template <>
struct Table<Timer> {
  static constexpr const char* kName = "timers";
  static constexpr const char* kColumns =
      "id, name, description, image_path, created_at, updated_at, accumulated_ms, running_since, last_reset_at";
  static void bind(Statement& s, const Timer& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.description).bind(4, v.imagePath).bind(5, v.createdAt);
    s.bind(6, v.updatedAt).bind(7, v.accumulatedMs).bind(8, v.runningSince).bind(9, v.lastResetAt);
  }
  static Timer read(const Statement& s) {
    Timer v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.description = s.str(2);
    v.imagePath = s.optStr(3);
    v.createdAt = s.i64(4);
    v.updatedAt = s.i64(5);
    v.accumulatedMs = s.i64(6);
    v.runningSince = s.optI64(7);
    v.lastResetAt = s.optI64(8);
    return v;
  }
};

template <>
struct Table<TimerSession> {
  static constexpr const char* kName = "timer_sessions";
  static constexpr const char* kColumns = "id, timer_id, timer_name, started_at, ended_at, duration_ms";
  static void bind(Statement& s, const TimerSession& v) {
    s.bind(1, v.id).bind(2, v.timerId).bind(3, v.timerName).bind(4, v.startedAt).bind(5, v.endedAt);
    s.bind(6, v.durationMs);
  }
  static TimerSession read(const Statement& s) {
    TimerSession v;
    v.id = s.str(0);
    v.timerId = s.str(1);
    v.timerName = s.str(2);
    v.startedAt = s.i64(3);
    v.endedAt = s.i64(4);
    v.durationMs = s.i64(5);
    return v;
  }
};

template <>
struct Table<AppUsageSession> {
  static constexpr const char* kName = "app_usage_sessions";
  static constexpr const char* kColumns = "id, app_name, app_path, started_at, ended_at, duration_ms";
  static void bind(Statement& s, const AppUsageSession& v) {
    s.bind(1, v.id).bind(2, v.appName).bind(3, v.appPath).bind(4, v.startedAt).bind(5, v.endedAt);
    s.bind(6, v.durationMs);
  }
  static AppUsageSession read(const Statement& s) {
    AppUsageSession v;
    v.id = s.str(0);
    v.appName = s.str(1);
    v.appPath = s.optStr(2);
    v.startedAt = s.i64(3);
    v.endedAt = s.i64(4);
    v.durationMs = s.i64(5);
    return v;
  }
};

template <>
struct Table<CodingSession> {
  static constexpr const char* kName = "coding_sessions";
  static constexpr const char* kColumns =
      "id, file_path, file_name, project_name, language, started_at, ended_at, duration_ms";
  static void bind(Statement& s, const CodingSession& v) {
    s.bind(1, v.id).bind(2, v.filePath).bind(3, v.fileName).bind(4, v.projectName).bind(5, v.language);
    s.bind(6, v.startedAt).bind(7, v.endedAt).bind(8, v.durationMs);
  }
  static CodingSession read(const Statement& s) {
    CodingSession v;
    v.id = s.str(0);
    v.filePath = s.str(1);
    v.fileName = s.str(2);
    v.projectName = s.optStr(3);
    v.language = s.str(4);
    v.startedAt = s.i64(5);
    v.endedAt = s.i64(6);
    v.durationMs = s.i64(7);
    return v;
  }
};

template <>
struct Table<ImportedCodingDay> {
  static constexpr const char* kName = "imported_coding_days";
  static constexpr const char* kColumns = "date, language, ms";
  static void bind(Statement& s, const ImportedCodingDay& v) { s.bind(1, v.date).bind(2, v.language).bind(3, v.ms); }
  static ImportedCodingDay read(const Statement& s) {
    ImportedCodingDay v;
    v.date = s.str(0);
    v.language = s.str(1);
    v.ms = s.i64(2);
    return v;
  }
};

template <>
struct Table<Project> {
  static constexpr const char* kName = "projects";
  static constexpr const char* kColumns =
      "id, name, description, image_path, sprint_size_days, sprint_start_date, created_at, updated_at";
  static void bind(Statement& s, const Project& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.description).bind(4, v.imagePath).bind(5, v.sprintSizeDays);
    s.bind(6, v.sprintStartDate).bind(7, v.createdAt).bind(8, v.updatedAt);
  }
  static Project read(const Statement& s) {
    Project v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.description = s.str(2);
    v.imagePath = s.optStr(3);
    v.sprintSizeDays = s.optI32(4);
    v.sprintStartDate = s.optI64(5);
    v.createdAt = s.i64(6);
    v.updatedAt = s.i64(7);
    return v;
  }
};

template <>
struct Table<Category> {
  static constexpr const char* kName = "categories";
  static constexpr const char* kColumns = "id, project_id, name, sort_order, created_at, updated_at";
  static void bind(Statement& s, const Category& v) {
    s.bind(1, v.id).bind(2, v.projectId).bind(3, v.name).bind(4, v.order).bind(5, v.createdAt).bind(6, v.updatedAt);
  }
  static Category read(const Statement& s) {
    Category v;
    v.id = s.str(0);
    v.projectId = s.str(1);
    v.name = s.str(2);
    v.order = s.i32(3);
    v.createdAt = s.i64(4);
    v.updatedAt = s.i64(5);
    return v;
  }
};

template <>
struct Table<Task> {
  static constexpr const char* kName = "tasks";
  static constexpr const char* kColumns =
      "id, category_id, parent_task_id, name, description, images, priority, status, status_changed_at, deadline, "
      "estimated_ms, accumulated_ms, running_since, deadline_notified_at, sprint_number, linked_timer_id, "
      "timer_target_ms, recurrence, completion_count, last_completed_at, next_due_at, sort_order, created_at, "
      "updated_at";
  static void bind(Statement& s, const Task& v) {
    s.bind(1, v.id).bind(2, v.categoryId).bind(3, v.parentTaskId).bind(4, v.name).bind(5, v.description);
    s.bind(6, toJsonText(v.images)).bind(7, toString(v.priority)).bind(8, toString(v.status));
    s.bind(9, v.statusChangedAt).bind(10, v.deadline).bind(11, v.estimatedMs).bind(12, v.accumulatedMs);
    s.bind(13, v.runningSince).bind(14, v.deadlineNotifiedAt).bind(15, v.sprintNumber).bind(16, v.linkedTimerId);
    s.bind(17, v.timerTargetMs);
    if (v.recurrence) s.bind(18, toJsonText(*v.recurrence));
    else s.bind(18, nullptr);
    s.bind(19, v.completionCount).bind(20, v.lastCompletedAt).bind(21, v.nextDueAt).bind(22, v.order);
    s.bind(23, v.createdAt).bind(24, v.updatedAt);
  }
  static Task read(const Statement& s) {
    Task v;
    v.id = s.str(0);
    v.categoryId = s.str(1);
    v.parentTaskId = s.optStr(2);
    v.name = s.str(3);
    v.description = s.str(4);
    v.images = fromJsonText<std::vector<std::string>>(s.str(5));
    v.priority = enumOr(s.str(6), TaskPriority::Medium);
    v.status = enumOr(s.str(7), TaskStatus::Todo);
    v.statusChangedAt = s.optI64(8);
    v.deadline = s.optI64(9);
    v.estimatedMs = s.optI64(10);
    v.accumulatedMs = s.i64(11);
    v.runningSince = s.optI64(12);
    v.deadlineNotifiedAt = s.optI64(13);
    v.sprintNumber = s.optI32(14);
    v.linkedTimerId = s.optStr(15);
    v.timerTargetMs = s.optI64(16);
    if (!s.isNull(17)) v.recurrence = fromJsonText<Recurrence>(s.str(17));
    v.completionCount = s.i32(18);
    v.lastCompletedAt = s.optI64(19);
    v.nextDueAt = s.optI64(20);
    v.order = s.i32(21);
    v.createdAt = s.i64(22);
    v.updatedAt = s.i64(23);
    return v;
  }
};

template <>
struct Table<Alarm> {
  static constexpr const char* kName = "alarms";
  static constexpr const char* kColumns =
      "id, name, hour, minute, repeat, days_of_week, enabled, last_triggered_at, created_at, updated_at";
  static void bind(Statement& s, const Alarm& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.hour).bind(4, v.minute).bind(5, toString(v.repeat));
    s.bind(6, toJsonText(v.daysOfWeek)).bind(7, v.enabled).bind(8, v.lastTriggeredAt).bind(9, v.createdAt);
    s.bind(10, v.updatedAt);
  }
  static Alarm read(const Statement& s) {
    Alarm v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.hour = s.i32(2);
    v.minute = s.i32(3);
    v.repeat = enumOr(s.str(4), AlarmRepeat::Once);
    v.daysOfWeek = fromJsonText<std::vector<int>>(s.str(5));
    v.enabled = s.boolean(6);
    v.lastTriggeredAt = s.optI64(7);
    v.createdAt = s.i64(8);
    v.updatedAt = s.i64(9);
    return v;
  }
};

template <>
struct Table<CountdownTimer> {
  static constexpr const char* kName = "countdown_timers";
  static constexpr const char* kColumns =
      "id, name, duration_ms, remaining_ms, status, ends_at, created_at, updated_at";
  static void bind(Statement& s, const CountdownTimer& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.durationMs).bind(4, v.remainingMs).bind(5, toString(v.status));
    s.bind(6, v.endsAt).bind(7, v.createdAt).bind(8, v.updatedAt);
  }
  static CountdownTimer read(const Statement& s) {
    CountdownTimer v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.durationMs = s.i64(2);
    v.remainingMs = s.i64(3);
    v.status = enumOr(s.str(4), CountdownTimerStatus::Idle);
    v.endsAt = s.optI64(5);
    v.createdAt = s.i64(6);
    v.updatedAt = s.i64(7);
    return v;
  }
};

template <>
struct Table<NoteGroup> {
  static constexpr const char* kName = "note_groups";
  static constexpr const char* kColumns = "id, name, color, sort_order, created_at, updated_at";
  static void bind(Statement& s, const NoteGroup& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.color).bind(4, v.order).bind(5, v.createdAt).bind(6, v.updatedAt);
  }
  static NoteGroup read(const Statement& s) {
    NoteGroup v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.color = s.optStr(2);
    v.order = s.i32(3);
    v.createdAt = s.i64(4);
    v.updatedAt = s.i64(5);
    return v;
  }
};

template <>
struct Table<Note> {
  static constexpr const char* kName = "notes";
  static constexpr const char* kColumns = "id, title, color, group_id, sort_order, blocks, created_at, updated_at";
  static void bind(Statement& s, const Note& v) {
    s.bind(1, v.id).bind(2, v.title).bind(3, v.color).bind(4, v.groupId).bind(5, v.order);
    s.bind(6, toJsonText(v.blocks)).bind(7, v.createdAt).bind(8, v.updatedAt);
  }
  static Note read(const Statement& s) {
    Note v;
    v.id = s.str(0);
    v.title = s.str(1);
    v.color = s.optStr(2);
    v.groupId = s.optStr(3);
    v.order = s.i32(4);
    v.blocks = fromJsonText<std::vector<NoteBlock>>(s.str(5));
    v.createdAt = s.i64(6);
    v.updatedAt = s.i64(7);
    return v;
  }
};

template <>
struct Table<NoteFile> {
  static constexpr const char* kName = "note_files";
  static constexpr const char* kColumns =
      "id, name, path, kind, group_id, parent_note_id, sort_order, created_at, updated_at";
  static void bind(Statement& s, const NoteFile& v) {
    s.bind(1, v.id).bind(2, v.name).bind(3, v.path).bind(4, toString(v.kind)).bind(5, v.groupId);
    s.bind(6, v.parentNoteId).bind(7, v.order).bind(8, v.createdAt).bind(9, v.updatedAt);
  }
  static NoteFile read(const Statement& s) {
    NoteFile v;
    v.id = s.str(0);
    v.name = s.str(1);
    v.path = s.str(2);
    v.kind = enumOr(s.str(3), NoteFileKind::Other);
    v.groupId = s.optStr(4);
    v.parentNoteId = s.optStr(5);
    v.order = s.i32(6);
    v.createdAt = s.i64(7);
    v.updatedAt = s.i64(8);
    return v;
  }
};

template <>
struct Table<CalendarCollection> {
  static constexpr const char* kName = "calendars";
  static constexpr const char* kColumns =
      "id, google_id, name, color, visible, read_only, is_primary, source, sort_order, created_at, updated_at";
  static void bind(Statement& s, const CalendarCollection& v) {
    s.bind(1, v.id).bind(2, v.googleId).bind(3, v.name).bind(4, v.color).bind(5, v.visible).bind(6, v.readOnly);
    s.bind(7, v.primary).bind(8, toString(v.source)).bind(9, v.order).bind(10, v.createdAt).bind(11, v.updatedAt);
  }
  static CalendarCollection read(const Statement& s) {
    CalendarCollection v;
    v.id = s.str(0);
    v.googleId = s.optStr(1);
    v.name = s.str(2);
    v.color = s.str(3);
    v.visible = s.boolean(4);
    v.readOnly = s.boolean(5);
    v.primary = s.boolean(6);
    v.source = enumOr(s.str(7), CalendarSource::Local);
    v.order = s.i32(8);
    v.createdAt = s.i64(9);
    v.updatedAt = s.i64(10);
    return v;
  }
};

template <>
struct Table<CalendarEvent> {
  static constexpr const char* kName = "calendar_events";
  static constexpr const char* kColumns =
      "id, calendar_id, source, google_event_id, recurring_event_id, title, description, location, all_day, "
      "start_ms, end_ms, recurrence, reminder_minutes, color, task_ids, pending_sync, google_updated_at, "
      "fired_reminders, created_at, updated_at";
  static void bind(Statement& s, const CalendarEvent& v) {
    s.bind(1, v.id).bind(2, v.calendarId).bind(3, toString(v.source)).bind(4, v.googleEventId);
    s.bind(5, v.recurringEventId).bind(6, v.title).bind(7, v.description).bind(8, v.location).bind(9, v.allDay);
    s.bind(10, v.startMs).bind(11, v.endMs);
    if (v.recurrence) s.bind(12, toJsonText(*v.recurrence));
    else s.bind(12, nullptr);
    s.bind(13, toJsonText(v.reminderMinutes)).bind(14, v.color).bind(15, toJsonText(v.taskIds));
    s.bind(16, v.pendingSync).bind(17, v.googleUpdatedAt).bind(18, toJsonText(v.firedReminders));
    s.bind(19, v.createdAt).bind(20, v.updatedAt);
  }
  static CalendarEvent read(const Statement& s) {
    CalendarEvent v;
    v.id = s.str(0);
    v.calendarId = s.str(1);
    v.source = enumOr(s.str(2), CalendarSource::Local);
    v.googleEventId = s.optStr(3);
    v.recurringEventId = s.optStr(4);
    v.title = s.str(5);
    v.description = s.str(6);
    v.location = s.str(7);
    v.allDay = s.boolean(8);
    v.startMs = s.i64(9);
    v.endMs = s.i64(10);
    if (!s.isNull(11)) v.recurrence = fromJsonText<CalendarRecurrence>(s.str(11));
    v.reminderMinutes = fromJsonText<std::vector<int>>(s.str(12));
    v.color = s.optStr(13);
    v.taskIds = fromJsonText<std::vector<std::string>>(s.str(14));
    v.pendingSync = s.boolean(15);
    v.googleUpdatedAt = s.optI64(16);
    v.firedReminders = fromJsonText<std::vector<std::string>>(s.str(17));
    v.createdAt = s.i64(18);
    v.updatedAt = s.i64(19);
    return v;
  }
};

// ---- SQL text built from the descriptions ------------------------------------------------

std::vector<std::string> splitColumns(const char* columns);
std::string buildInsertSql(const char* table, const char* columns);
std::string buildUpdateSql(const char* table, const char* columns);
std::string buildSelectSql(const char* table, const char* columns);

template <class T>
const std::string& insertSql() {
  static const std::string s = buildInsertSql(Table<T>::kName, Table<T>::kColumns);
  return s;
}
template <class T>
const std::string& updateSql() {
  static const std::string s = buildUpdateSql(Table<T>::kName, Table<T>::kColumns);
  return s;
}
template <class T>
const std::string& selectSql() {
  static const std::string s = buildSelectSql(Table<T>::kName, Table<T>::kColumns);
  return s;
}

// ---- Generic CRUD -------------------------------------------------------------------------

// `suffix` is everything after "SELECT <cols> FROM <table>", e.g.
// "WHERE category_id = ?1 ORDER BY seq". `binder` binds its parameters.
template <class T, class Binder>
std::vector<T> select(Database& db, const std::string& suffix, Binder&& binder) {
  auto st = db.prepare(selectSql<T>() + " " + suffix);
  binder(st);
  std::vector<T> out;
  while (st.step()) out.push_back(Table<T>::read(st));
  return out;
}

template <class T>
std::vector<T> selectAll(Database& db) {
  return select<T>(db, "ORDER BY seq", [](Statement&) {});
}

template <class T>
std::optional<T> findById(Database& db, const std::string& id) {
  auto st = db.prepare(selectSql<T>() + " WHERE id = ?1");
  st.bind(1, id);
  if (!st.step()) return std::nullopt;
  return Table<T>::read(st);
}

template <class T>
T mustFindById(Database& db, const std::string& id, const char* label) {
  auto v = findById<T>(db, id);
  if (!v) throw NotFound(std::string(label) + " not found: " + id);
  return std::move(*v);
}

template <class T>
void insert(Database& db, const T& v) {
  auto st = db.prepare(insertSql<T>());
  Table<T>::bind(st, v);
  st.run();
}

template <class T>
bool update(Database& db, const T& v) {
  auto st = db.prepare(updateSql<T>());
  Table<T>::bind(st, v);
  st.run();
  db.bumpTableEpoch(Table<T>::kName);
  return db.changes() > 0;
}

template <class T>
void deleteById(Database& db, const std::string& id) {
  auto st = db.prepare(std::string("DELETE FROM ") + Table<T>::kName + " WHERE id = ?1");
  st.bind(1, id);
  st.run();
  db.bumpTableEpoch(Table<T>::kName);
}

template <class T>
void deleteAll(Database& db) {
  db.exec(std::string("DELETE FROM ") + Table<T>::kName);
  db.bumpTableEpoch(Table<T>::kName);
}

// The whole table becomes `items`, in this order (writeJsonFile of an array).
template <class T>
void replaceAll(Database& db, const std::vector<T>& items) {
  deleteAll<T>(db);
  for (const auto& v : items) insert(db, v);
}

template <class T>
int64_t count(Database& db) {
  auto st = db.prepare(std::string("SELECT COUNT(*) FROM ") + Table<T>::kName);
  st.step();
  return st.i64(0);
}

// ---- kv documents ---------------------------------------------------------------------------

std::optional<std::string> kvGet(Database& db, const std::string& key);
void kvSet(Database& db, const std::string& key, const std::string& value);
void kvDelete(Database& db, const std::string& key);

// kv keys (named after the JSON files they replace).
inline constexpr const char* kKvSettings = "settings";
inline constexpr const char* kKvWakaTimeImport = "wakatime-import";
inline constexpr const char* kKvGoogleCalendar = "google-calendar";
inline constexpr const char* kKvOverlayPins = "overlay-pins";

}  // namespace shiba::core::rows
