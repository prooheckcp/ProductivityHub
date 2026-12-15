#include "shiba/core/importer.hpp"

#include <chrono>
#include <cmath>
#include <sstream>

#include "infra/file_util.hpp"
#include "infra/text_util.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "storage/rows.hpp"

namespace shiba::core {
namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

struct LegacyFiles {
  std::map<std::string, json> parsed;  // file name -> content (only files that exist and are non-empty)
};

class ImportError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// store/jsonFile.ts readJsonFile: missing or blank -> fallback (not present here).
LegacyFiles readLegacyFiles(const fs::path& dataDir, std::vector<std::string>& filesRead) {
  LegacyFiles out;
  for (const auto& name : legacyJsonFileNames()) {
    const fs::path path = dataDir / name;
    std::error_code ec;
    if (!fs::exists(path, ec)) continue;
    auto raw = files::readFile(path);
    if (!raw) throw ImportError("cannot read " + path.string());
    if (text::jsTrim(*raw).empty()) continue;
    std::string err;
    auto j = parseJson(*raw, &err);
    if (!j) throw ImportError(name + " is not valid JSON: " + err);
    out.parsed[name] = std::move(*j);
    filesRead.push_back(name);
  }
  return out;
}

const json* find(const LegacyFiles& f, const std::string& name) {
  auto it = f.parsed.find(name);
  return it == f.parsed.end() ? nullptr : &it->second;
}

// The array a list file holds ([] when the file is absent). Anything else is an error.
const json& arrayOf(const LegacyFiles& f, const std::string& name) {
  static const json kEmpty = json::array();
  const json* j = find(f, name);
  if (!j) return kEmpty;
  if (!j->is_array()) throw ImportError(name + " does not hold a JSON array");
  return *j;
}

template <class T>
std::vector<T> listOf(const json& array) {
  std::vector<T> out;
  out.reserve(array.size());
  for (const auto& item : array) out.push_back(item.get<T>());
  return out;
}

// computeTotalTrackedMs: sum of (s.durationMs || 0), converted the same way the
// model reader converts numbers.
int64_t sumDurations(const json& array) {
  int64_t total = 0;
  for (const auto& s : array) {
    if (!s.is_object()) continue;
    auto it = s.find("durationMs");
    if (it == s.end()) continue;
    if (it->is_number_integer()) total += it->get<int64_t>();
    else if (it->is_number_float() && std::isfinite(it->get<double>())) total += std::llround(it->get<double>());
  }
  return total;
}

int64_t countRows(Database& db, const char* table) {
  auto st = db.prepare(std::string("SELECT COUNT(*) FROM ") + table);
  st.step();
  return st.i64(0);
}

int64_t sumRows(Database& db, const char* table) {
  auto st = db.prepare(std::string("SELECT COALESCE(SUM(duration_ms), 0) FROM ") + table);
  st.step();
  return st.i64(0);
}

ImportTotals databaseTotals(Database& db) {
  ImportTotals t;
  t.rows["timers"] = countRows(db, "timers");
  t.rows["timerSessions"] = countRows(db, "timer_sessions");
  t.rows["appUsageSessions"] = countRows(db, "app_usage_sessions");
  t.rows["codingSessions"] = countRows(db, "coding_sessions");
  t.rows["importedCodingDays"] = countRows(db, "imported_coding_days");
  t.rows["projects"] = countRows(db, "projects");
  t.rows["categories"] = countRows(db, "categories");
  t.rows["tasks"] = countRows(db, "tasks");
  t.rows["alarms"] = countRows(db, "alarms");
  t.rows["countdownTimers"] = countRows(db, "countdown_timers");
  t.rows["notes"] = countRows(db, "notes");
  t.rows["noteGroups"] = countRows(db, "note_groups");
  t.rows["noteFiles"] = countRows(db, "note_files");
  t.rows["calendars"] = countRows(db, "calendars");
  t.rows["calendarEvents"] = countRows(db, "calendar_events");
  t.rows["achievementUnlocks"] = countRows(db, "achievement_unlocks");
  {
    int64_t pins = 0;
    if (auto raw = rows::kvGet(db, rows::kKvOverlayPins)) {
      auto j = json::parse(*raw, nullptr, false);
      if (j.is_array()) pins = static_cast<int64_t>(j.size());
    }
    t.rows["overlayPins"] = pins;
  }
  t.timerSessionMs = sumRows(db, "timer_sessions");
  t.appUsageMs = sumRows(db, "app_usage_sessions");
  t.codingMs = sumRows(db, "coding_sessions");
  return t;
}

std::string describeMismatch(const ImportTotals& a, const ImportTotals& b) {
  std::ostringstream ss;
  for (const auto& [k, v] : a.rows) {
    auto it = b.rows.find(k);
    const int64_t other = it == b.rows.end() ? -1 : it->second;
    if (other != v) ss << k << ": json " << v << " vs db " << other << "; ";
  }
  if (a.timerSessionMs != b.timerSessionMs)
    ss << "timer session ms: json " << a.timerSessionMs << " vs db " << b.timerSessionMs << "; ";
  if (a.appUsageMs != b.appUsageMs) ss << "app usage ms: json " << a.appUsageMs << " vs db " << b.appUsageMs << "; ";
  if (a.codingMs != b.codingMs) ss << "coding ms: json " << a.codingMs << " vs db " << b.codingMs << "; ";
  return ss.str();
}

void removeDatabaseFiles(const fs::path& dbPath) {
  std::error_code ec;
  for (const char* suffix : {"", "-wal", "-shm", "-journal"}) {
    fs::path p = dbPath;
    p += suffix;
    fs::remove(p, ec);
  }
}

// Inserts everything; returns the totals expected from the JSON.
ImportTotals insertAll(Database& db, const LegacyFiles& f) {
  ImportTotals expect;

  const json& timers = arrayOf(f, "timers.json");
  const json& timerSessions = arrayOf(f, "timer-sessions.json");
  const json& appUsage = arrayOf(f, "app-usage-sessions.json");
  const json& coding = arrayOf(f, "coding-sessions.json");
  const json& importedDays = arrayOf(f, "imported-coding.json");
  const json& projects = arrayOf(f, "projects.json");
  const json& categories = arrayOf(f, "categories.json");
  const json& tasks = arrayOf(f, "tasks.json");
  const json& alarms = arrayOf(f, "alarms.json");
  const json& countdowns = arrayOf(f, "countdown-timers.json");
  const json& notes = arrayOf(f, "notes.json");
  const json& groups = arrayOf(f, "note-groups.json");
  const json& noteFiles = arrayOf(f, "note-files.json");
  const json& calendars = arrayOf(f, "calendars.json");
  const json& events = arrayOf(f, "calendar-events.json");
  const json& pins = arrayOf(f, "overlay-pins.json");

  for (const auto& v : listOf<Timer>(timers)) rows::insert(db, v);
  for (const auto& v : listOf<TimerSession>(timerSessions)) rows::insert(db, v);
  for (const auto& v : listOf<AppUsageSession>(appUsage)) rows::insert(db, v);
  for (const auto& v : listOf<CodingSession>(coding)) rows::insert(db, v);
  for (const auto& v : listOf<ImportedCodingDay>(importedDays)) rows::insert(db, v);
  for (const auto& v : listOf<Project>(projects)) rows::insert(db, v);
  for (const auto& v : listOf<Category>(categories)) rows::insert(db, v);
  for (const auto& v : listOf<Task>(tasks)) rows::insert(db, v);
  for (const auto& v : listOf<Alarm>(alarms)) rows::insert(db, v);
  for (const auto& v : listOf<CountdownTimer>(countdowns)) rows::insert(db, v);
  for (const auto& v : notesFromJson(notes)) rows::insert(db, v);
  for (const auto& v : listOf<NoteGroup>(groups)) rows::insert(db, v);
  for (const auto& v : listOf<NoteFile>(noteFiles)) rows::insert(db, v);
  // Stored calendars only: the 'local-default' calendar is added on read, as in TS.
  for (const auto& v : listOf<CalendarCollection>(calendars)) rows::insert(db, v);
  for (const auto& v : listOf<CalendarEvent>(events)) rows::insert(db, v);

  // Single documents are kept as the JSON the file held; the stores read them
  // with the TS defaults applied.
  auto kv = [&](const char* file, const char* key) {
    if (const json* j = find(f, file)) rows::kvSet(db, key, j->dump());
  };
  kv("settings.json", rows::kKvSettings);
  kv("wakatime-import.json", rows::kKvWakaTimeImport);
  kv("google-calendar.json", rows::kKvGoogleCalendar);
  kv("overlay-pins.json", rows::kKvOverlayPins);

  int64_t unlocks = 0;
  if (const json* a = find(f, "achievements.json")) {
    // { ...DEFAULT_PROGRESS, ...stored }
    const AchievementProgress progress = a->get<AchievementProgress>();
    if (!restoreAchievementProgress(db, progress)) throw ImportError("achievements: " + db.lastError());
    if (a->is_object() && a->contains("unlocked") && (*a)["unlocked"].is_object()) {
      for (const auto& [k, v] : (*a)["unlocked"].items()) {
        if (v.is_number()) ++unlocks;
      }
    }
  }

  expect.rows["timers"] = static_cast<int64_t>(timers.size());
  expect.rows["timerSessions"] = static_cast<int64_t>(timerSessions.size());
  expect.rows["appUsageSessions"] = static_cast<int64_t>(appUsage.size());
  expect.rows["codingSessions"] = static_cast<int64_t>(coding.size());
  expect.rows["importedCodingDays"] = static_cast<int64_t>(importedDays.size());
  expect.rows["projects"] = static_cast<int64_t>(projects.size());
  expect.rows["categories"] = static_cast<int64_t>(categories.size());
  expect.rows["tasks"] = static_cast<int64_t>(tasks.size());
  expect.rows["alarms"] = static_cast<int64_t>(alarms.size());
  expect.rows["countdownTimers"] = static_cast<int64_t>(countdowns.size());
  expect.rows["notes"] = static_cast<int64_t>(notes.size());
  expect.rows["noteGroups"] = static_cast<int64_t>(groups.size());
  expect.rows["noteFiles"] = static_cast<int64_t>(noteFiles.size());
  expect.rows["calendars"] = static_cast<int64_t>(calendars.size());
  expect.rows["calendarEvents"] = static_cast<int64_t>(events.size());
  expect.rows["achievementUnlocks"] = unlocks;
  expect.rows["overlayPins"] = static_cast<int64_t>(pins.size());
  expect.timerSessionMs = sumDurations(timerSessions);
  expect.appUsageMs = sumDurations(appUsage);
  expect.codingMs = sumDurations(coding);
  return expect;
}

}  // namespace

const std::vector<std::string>& legacyJsonFileNames() {
  static const std::vector<std::string> kNames = {
      "settings.json",        "timers.json",           "timer-sessions.json", "app-usage-sessions.json",
      "coding-sessions.json", "imported-coding.json",  "wakatime-import.json", "projects.json",
      "categories.json",      "tasks.json",            "alarms.json",         "countdown-timers.json",
      "notes.json",           "note-groups.json",      "note-files.json",     "calendars.json",
      "calendar-events.json", "google-calendar.json",  "achievements.json",   "overlay-pins.json"};
  return kNames;
}

bool hasLegacyJson(const fs::path& dataDir) {
  std::error_code ec;
  for (const auto& name : legacyJsonFileNames()) {
    if (fs::exists(dataDir / name, ec)) return true;
  }
  return false;
}

ImportReport importLegacyJson(const fs::path& dataDir, const fs::path& dbPath, const ImportOptions& options) {
  const auto started = std::chrono::steady_clock::now();
  ImportReport report;
  auto finish = [&] {
    report.elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return report;
  };
  std::error_code ec;
  if (fs::exists(dbPath, ec)) {
    report.error = dbPath.string() + " already exists";
    return finish();
  }
  fs::path tmpPath = dbPath;
  tmpPath += ".importing";
  removeDatabaseFiles(tmpPath);  // a crashed earlier attempt

  LegacyFiles legacy;
  try {
    legacy = readLegacyFiles(dataDir, report.filesRead);
  } catch (const std::exception& e) {
    report.error = e.what();
    return finish();
  }

  {
    Database::Options dbOptions;
    dbOptions.publishEvents = false;
    std::string err;
    auto db = Database::open(tmpPath, dbOptions, &err);
    if (!db) {
      removeDatabaseFiles(tmpPath);
      report.error = err;
      return finish();
    }
    std::string verifyError;
    const bool ok = db->transaction(
        [&] {
          report.json = insertAll(*db, legacy);
          if (options.beforeVerify) options.beforeVerify(*db);
          report.db = databaseTotals(*db);
          if (!(report.db == report.json)) {
            verifyError = "import verification failed: " + describeMismatch(report.json, report.db);
            throw ImportError(verifyError);
          }
        },
        &err);
    if (!ok) {
      db.reset();
      removeDatabaseFiles(tmpPath);
      report.error = verifyError.empty() ? err : verifyError;
      return finish();
    }
  }  // closes the database: WAL is checkpointed and removed

  fs::rename(tmpPath, dbPath, ec);
  if (ec) {
    removeDatabaseFiles(tmpPath);
    report.error = "cannot move imported database into place: " + ec.message();
    return finish();
  }
  report.ok = true;
  report.imported = true;
  return finish();
}

OpenIdentityResult openIdentityDatabase(const fs::path& identityRoot, const ImportOptions& options,
                                        const Database::Options& dbOptions) {
  OpenIdentityResult result;
  const fs::path dataDir = dataDirOf(identityRoot);
  const fs::path dbPath = databasePathOf(identityRoot);
  std::error_code ec;
  if (!fs::exists(dbPath, ec) && hasLegacyJson(dataDir)) {
    ImportReport report = importLegacyJson(dataDir, dbPath, options);
    result.import = report;
    if (!report.ok) {
      result.error = report.error;
      return result;
    }
  }
  std::string err;
  result.db = Database::open(dbPath, dbOptions, &err);
  if (!result.db) result.error = err;
  return result;
}

}  // namespace shiba::core
