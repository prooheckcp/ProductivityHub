// The SQLite schema, as ordered migrations. Never edit a migration that has
// shipped; add a new one.
//
// Layout notes:
// - Every list table has `seq INTEGER PRIMARY KEY`: rows are read back ORDER BY
//   seq, which reproduces the array order of the TypeScript JSON files (the app
//   shows things in insertion order and some screens depend on it). An explicit
//   INTEGER PRIMARY KEY also survives VACUUM, unlike an implicit rowid.
// - Entity ids are UNIQUE. Session ids are not indexed: nothing looks a session
//   up by id, and every extra index costs on the once-a-minute append.
// - No FOREIGN KEY clauses: the TypeScript data (and bundles restored from the
//   cloud) can hold dangling references the app tolerates, e.g. events on the
//   virtual 'local-default' calendar or tasks whose category is gone. Cascades
//   (deleteProject, deleteTask, ...) are done in code exactly as the TS stores do.
// - Deeply nested values the screens never filter on are JSON text columns:
//   note blocks, task images/recurrence, alarm weekdays, event recurrence,
//   reminders, task links and fired reminders.
// - Single-document state (settings, WakaTime import state, stored Google
//   state, overlay pins) lives in `kv` as the JSON the TS file held.
#include "shiba/core/database.hpp"

namespace shiba::core {

const std::vector<Migration>& schemaMigrations() {
  static const std::vector<Migration> kMigrations = {
      {1, "initial schema", R"SQL(
CREATE TABLE kv (
  key TEXT PRIMARY KEY,
  value TEXT NOT NULL
) WITHOUT ROWID;

CREATE TABLE timers (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  description TEXT NOT NULL,
  image_path TEXT,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  accumulated_ms INTEGER NOT NULL,
  running_since INTEGER,
  last_reset_at INTEGER
);

CREATE TABLE timer_sessions (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL,
  timer_id TEXT NOT NULL,
  timer_name TEXT NOT NULL,
  started_at INTEGER NOT NULL,
  ended_at INTEGER NOT NULL,
  duration_ms INTEGER NOT NULL
);
CREATE INDEX timer_sessions_started ON timer_sessions (started_at);
CREATE INDEX timer_sessions_ended ON timer_sessions (ended_at);
CREATE INDEX timer_sessions_timer ON timer_sessions (timer_id, started_at);

CREATE TABLE app_usage_sessions (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL,
  app_name TEXT NOT NULL,
  app_path TEXT,
  started_at INTEGER NOT NULL,
  ended_at INTEGER NOT NULL,
  duration_ms INTEGER NOT NULL
);
CREATE INDEX app_usage_started ON app_usage_sessions (started_at);
CREATE INDEX app_usage_ended ON app_usage_sessions (ended_at);
CREATE INDEX app_usage_app ON app_usage_sessions (app_name, started_at);

CREATE TABLE coding_sessions (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL,
  file_path TEXT NOT NULL,
  file_name TEXT NOT NULL,
  project_name TEXT,
  language TEXT NOT NULL,
  started_at INTEGER NOT NULL,
  ended_at INTEGER NOT NULL,
  duration_ms INTEGER NOT NULL
);
CREATE INDEX coding_started ON coding_sessions (started_at);
CREATE INDEX coding_ended ON coding_sessions (ended_at);
CREATE INDEX coding_language ON coding_sessions (language, started_at);
CREATE INDEX coding_project ON coding_sessions (project_name, started_at);

CREATE TABLE imported_coding_days (
  seq INTEGER PRIMARY KEY,
  date TEXT NOT NULL,
  language TEXT NOT NULL,
  ms INTEGER NOT NULL
);
CREATE INDEX imported_coding_date ON imported_coding_days (date);
CREATE INDEX imported_coding_language ON imported_coding_days (language, date);

CREATE TABLE projects (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  description TEXT NOT NULL,
  image_path TEXT,
  sprint_size_days INTEGER,
  sprint_start_date INTEGER,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE categories (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  project_id TEXT NOT NULL,
  name TEXT NOT NULL,
  sort_order INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX categories_project ON categories (project_id);

CREATE TABLE tasks (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  category_id TEXT NOT NULL,
  parent_task_id TEXT,
  name TEXT NOT NULL,
  description TEXT NOT NULL,
  images TEXT NOT NULL,
  priority TEXT NOT NULL,
  status TEXT NOT NULL,
  status_changed_at INTEGER,
  deadline INTEGER,
  estimated_ms INTEGER,
  accumulated_ms INTEGER NOT NULL,
  running_since INTEGER,
  deadline_notified_at INTEGER,
  sprint_number INTEGER,
  linked_timer_id TEXT,
  timer_target_ms INTEGER,
  recurrence TEXT,
  completion_count INTEGER NOT NULL,
  last_completed_at INTEGER,
  next_due_at INTEGER,
  sort_order INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX tasks_category ON tasks (category_id, parent_task_id);
CREATE INDEX tasks_parent ON tasks (parent_task_id);
CREATE INDEX tasks_linked_timer ON tasks (linked_timer_id) WHERE linked_timer_id IS NOT NULL;
CREATE INDEX tasks_status_changed ON tasks (status, status_changed_at);

CREATE TABLE alarms (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  hour INTEGER NOT NULL,
  minute INTEGER NOT NULL,
  repeat TEXT NOT NULL,
  days_of_week TEXT NOT NULL,
  enabled INTEGER NOT NULL,
  last_triggered_at INTEGER,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE countdown_timers (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  duration_ms INTEGER NOT NULL,
  remaining_ms INTEGER NOT NULL,
  status TEXT NOT NULL,
  ends_at INTEGER,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE note_groups (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  color TEXT,
  sort_order INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE notes (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  title TEXT NOT NULL,
  color TEXT,
  group_id TEXT,
  sort_order INTEGER NOT NULL,
  blocks TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX notes_group ON notes (group_id);

CREATE TABLE note_files (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  path TEXT NOT NULL,
  kind TEXT NOT NULL,
  group_id TEXT,
  parent_note_id TEXT,
  sort_order INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX note_files_parent ON note_files (parent_note_id, group_id);

CREATE TABLE calendars (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  google_id TEXT,
  name TEXT NOT NULL,
  color TEXT NOT NULL,
  visible INTEGER NOT NULL,
  read_only INTEGER NOT NULL,
  is_primary INTEGER NOT NULL,
  source TEXT NOT NULL,
  sort_order INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE TABLE calendar_events (
  seq INTEGER PRIMARY KEY,
  id TEXT NOT NULL UNIQUE,
  calendar_id TEXT NOT NULL,
  source TEXT NOT NULL,
  google_event_id TEXT,
  recurring_event_id TEXT,
  title TEXT NOT NULL,
  description TEXT NOT NULL,
  location TEXT NOT NULL,
  all_day INTEGER NOT NULL,
  start_ms INTEGER NOT NULL,
  end_ms INTEGER NOT NULL,
  recurrence TEXT,
  reminder_minutes TEXT NOT NULL,
  color TEXT,
  task_ids TEXT NOT NULL,
  pending_sync INTEGER NOT NULL,
  google_updated_at INTEGER,
  fired_reminders TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX calendar_events_calendar ON calendar_events (calendar_id, google_event_id);
CREATE INDEX calendar_events_start ON calendar_events (start_ms);
CREATE INDEX calendar_events_pending ON calendar_events (pending_sync) WHERE pending_sync = 1;

CREATE TABLE achievement_counters (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  timers_created INTEGER NOT NULL DEFAULT 0,
  tasks_completed INTEGER NOT NULL DEFAULT 0,
  dev_tools_ms INTEGER NOT NULL DEFAULT 0,
  timer_usage_ms INTEGER NOT NULL DEFAULT 0,
  coding_ms INTEGER NOT NULL DEFAULT 0,
  notes_created INTEGER NOT NULL DEFAULT 0,
  note_cells_created INTEGER NOT NULL DEFAULT 0,
  gaming_ms INTEGER NOT NULL DEFAULT 0
);
INSERT INTO achievement_counters (id) VALUES (1);

CREATE TABLE achievement_unlocks (
  achievement_id TEXT PRIMARY KEY,
  unlocked_at INTEGER NOT NULL
) WITHOUT ROWID;
)SQL"},
  };
  return kMigrations;
}

}  // namespace shiba::core
