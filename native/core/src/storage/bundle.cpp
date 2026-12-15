#include "shiba/core/bundle.hpp"

#include <algorithm>

#include "infra/file_util.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {
namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

template <class T>
void field(const json& j, const char* key, std::optional<std::vector<T>>& out) {
  auto it = j.find(key);
  if (it == j.end() || !it->is_array()) return;
  std::vector<T> v;
  v.reserve(it->size());
  for (const auto& item : *it) v.push_back(item.get<T>());
  out = std::move(v);
}

template <class T>
void field(const json& j, const char* key, std::optional<T>& out) {
  auto it = j.find(key);
  if (it == j.end() || !it->is_object()) return;
  out = it->get<T>();
}

}  // namespace

DataBundle buildBundle(Database& db) {
  DataBundle b;
  auto lock = db.lock();  // one consistent snapshot
  b.exportedAt = nowMs();
  b.settings = getSettings(db);
  b.timers = listTimers(db);
  b.timerSessions = listTimerSessions(db);
  b.appUsageSessions = listAppUsageSessions(db);
  b.projects = listProjects(db);
  b.categories = listCategories(db);
  b.tasks = listTasks(db);
  b.achievements = getAchievementProgress(db);
  b.alarms = listAlarms(db);
  b.countdownTimers = listCountdownTimers(db);
  b.codingSessions = listCodingSessions(db);
  b.importedCodingDays = listImportedCodingDays(db);
  b.notes = listNotes(db);
  b.noteGroups = listNoteGroups(db);
  b.noteFiles = listNoteFiles(db);
  b.calendars = listCalendars(db);
  b.calendarEvents = listEvents(db);
  return b;
}

nlohmann::ordered_json bundleToJson(const DataBundle& bundle) { return nlohmann::ordered_json(bundle); }

std::string serializeBundle(const DataBundle& bundle) { return dumpLikeJs(bundleToJson(bundle)); }

PartialDataBundle partialBundleFromJson(const json& j) {
  PartialDataBundle b;
  if (!j.is_object()) return b;
  if (auto it = j.find("exportedAt"); it != j.end() && it->is_number()) {
    b.exportedAt = it->is_number_integer() ? it->get<int64_t>() : static_cast<int64_t>(it->get<double>());
  }
  field(j, "settings", b.settings);
  field(j, "timers", b.timers);
  field(j, "timerSessions", b.timerSessions);
  field(j, "appUsageSessions", b.appUsageSessions);
  field(j, "projects", b.projects);
  field(j, "categories", b.categories);
  field(j, "tasks", b.tasks);
  field(j, "achievements", b.achievements);
  field(j, "alarms", b.alarms);
  field(j, "countdownTimers", b.countdownTimers);
  field(j, "codingSessions", b.codingSessions);
  field(j, "importedCodingDays", b.importedCodingDays);
  if (auto it = j.find("notes"); it != j.end() && it->is_array()) b.notes = notesFromJson(*it);
  field(j, "noteGroups", b.noteGroups);
  field(j, "noteFiles", b.noteFiles);
  field(j, "calendars", b.calendars);
  field(j, "calendarEvents", b.calendarEvents);
  return b;
}

PartialDataBundle toPartial(const DataBundle& d) {
  PartialDataBundle b;
  b.exportedAt = d.exportedAt;
  b.settings = d.settings;
  b.timers = d.timers;
  b.timerSessions = d.timerSessions;
  b.appUsageSessions = d.appUsageSessions;
  b.projects = d.projects;
  b.categories = d.categories;
  b.tasks = d.tasks;
  b.achievements = d.achievements;
  b.alarms = d.alarms;
  b.countdownTimers = d.countdownTimers;
  b.codingSessions = d.codingSessions;
  b.importedCodingDays = d.importedCodingDays;
  b.notes = d.notes;
  b.noteGroups = d.noteGroups;
  b.noteFiles = d.noteFiles;
  b.calendars = d.calendars;
  b.calendarEvents = d.calendarEvents;
  return b;
}

std::optional<PartialDataBundle> parseBundle(const std::string& text, std::string* error) {
  auto j = parseJson(text, error);
  if (!j) return std::nullopt;
  if (!j->is_object()) {
    if (error) *error = "not a data bundle (expected a JSON object)";
    return std::nullopt;
  }
  return partialBundleFromJson(*j);
}

bool restoreBundle(Database& db, const PartialDataBundle& b, const RestoreOptions& options, std::string* error) {
  return db.transaction(
      [&] {
        auto check = [&](bool ok, const char* what) {
          if (!ok) throw DbError(std::string("restore ") + what + " failed: " + db.lastError());
        };
        if (b.settings && !options.skipSettings) check(setSettings(db, *b.settings), "settings");
        check(restoreTimersData(db, b.timers.value_or(std::vector<Timer>{}),
                                b.timerSessions.value_or(std::vector<TimerSession>{})),
              "timers");
        check(restoreAppUsageSessions(db, b.appUsageSessions.value_or(std::vector<AppUsageSession>{})), "app usage");
        check(restoreTodoData(db, b.projects.value_or(std::vector<Project>{}),
                              b.categories.value_or(std::vector<Category>{}), b.tasks.value_or(std::vector<Task>{})),
              "to-do");
        if (b.achievements) check(restoreAchievementProgress(db, *b.achievements), "achievements");
        if (b.alarms) check(restoreAlarms(db, *b.alarms), "alarms");
        if (b.countdownTimers) check(restoreCountdownTimers(db, *b.countdownTimers), "countdown timers");
        if (b.codingSessions) check(restoreCodingSessions(db, *b.codingSessions), "coding sessions");
        if (b.importedCodingDays) check(replaceImportedCodingDays(db, *b.importedCodingDays), "imported coding");
        if (b.notes || b.noteGroups || b.noteFiles) {
          check(restoreNotesData(db, b.notes.value_or(std::vector<Note>{}), b.noteGroups.value_or(std::vector<NoteGroup>{}),
                                 b.noteFiles.value_or(std::vector<NoteFile>{})),
                "notes");
        }
        // Google rows are filtered out by restoreCalendarData: a bundle can't
        // carry a working Google connection with it.
        if (b.calendars || b.calendarEvents) {
          check(restoreCalendarData(db, b.calendars.value_or(std::vector<CalendarCollection>{}),
                                    b.calendarEvents.value_or(std::vector<CalendarEvent>{})),
                "calendar");
        }
      },
      error);
}

bool restoreSyncedBundle(Database& db, const fs::path& identityRoot, const PartialDataBundle& bundle,
                         std::string* error) {
  // Always snapshot the current data first: a restore overwrites the live data.
  backupCurrentData(db, identityRoot, "pre-restore");
  return db.transaction(
      [&] {
        std::string err;
        if (!restoreBundle(db, bundle, RestoreOptions{true}, &err)) throw DbError(err);
        if (bundle.settings) {
          // pickSyncedSettings (shared/syncBundle.ts): theme + language follow the person.
          AppSettingsPatch patch;
          patch.backgroundGradient = bundle.settings->backgroundGradient;
          patch.font = bundle.settings->font;
          patch.textColor = bundle.settings->textColor;
          patch.language = bundle.settings->language;
          updateSettings(db, patch);
        }
      },
      error);
}

std::string defaultExportFileName(TimeMs now) { return "shiba-tracker-export-" + utcDateKey(now) + ".json"; }

bool exportDataToFile(Database& db, const fs::path& file, std::string* error) {
  return files::writeFileAtomic(file, serializeBundle(buildBundle(db)), error);
}

bool importDataFromFile(Database& db, const fs::path& file, std::string* error) {
  auto raw = files::readFile(file);
  if (!raw) {
    if (error) *error = "cannot read " + file.string();
    return false;
  }
  auto bundle = parseBundle(*raw, error);
  if (!bundle) return false;
  return restoreBundle(db, *bundle, {}, error);
}

bool backupCurrentData(Database& db, const fs::path& identityRoot, const std::string& reason, std::string* error) {
  try {
    std::string stamp = toIsoString(nowMs());
    std::replace(stamp.begin(), stamp.end(), ':', '-');
    std::replace(stamp.begin(), stamp.end(), '.', '-');
    const fs::path backupsRoot = identityRoot / "backups";
    const fs::path target = backupsRoot / (stamp + "_" + reason);
    fs::create_directories(target);
    if (!db.backupTo(target / "shiba.db", error)) return false;
    // Prune to the 10 most recent backups.
    std::vector<fs::path> entries;
    for (const auto& e : fs::directory_iterator(backupsRoot)) entries.push_back(e.path());
    std::sort(entries.begin(), entries.end(),
              [](const fs::path& a, const fs::path& b) { return a.filename().string() < b.filename().string(); });
    if (entries.size() > 10) {
      for (size_t i = 0; i < entries.size() - 10; ++i) fs::remove_all(entries[i]);
    }
    return true;
  } catch (const std::exception& e) {
    if (error) *error = e.what();
    return false;
  }
}

}  // namespace shiba::core
