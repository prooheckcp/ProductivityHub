// Legacy JSON import: counts, totals, normalisation, rollback on mismatch.
#include <doctest/doctest.h>

#include <cstdlib>
#include <iostream>

#include "core_data_support.hpp"
#include "shiba/core/importer.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"

using namespace shiba;
using namespace shiba::core;
namespace fs = std::filesystem;

namespace {

// A guest folder as the Electron app leaves it, including old shapes.
void writeLegacyFolder(const fs::path& root) {
  const fs::path d = root / "data";
  test::writeText(d / "settings.json", R"({"backgroundGradient":"sunset","buttonGradient":"old","font":"mono","textColor":null,"launchAtLogin":false,"showTimerOverlay":true})");
  test::writeText(d / "timers.json", R"([{"id":"t1","name":"Focus","description":"","imagePath":null,"createdAt":1,"updatedAt":2,"accumulatedMs":3000,"runningSince":null,"lastResetAt":null}])");
  test::writeText(d / "timer-sessions.json", R"([
    {"id":"s1","timerId":"t1","timerName":"Focus","startedAt":10,"endedAt":2010,"durationMs":2000},
    {"id":"s2","timerId":"t1","timerName":"Focus","startedAt":3000,"endedAt":4000,"durationMs":1000}])");
  test::writeText(d / "app-usage-sessions.json", R"([
    {"id":"a1","appName":"Finder","startedAt":1,"endedAt":2,"durationMs":1},
    {"id":"a2","appName":"Visual Studio Code","appPath":"/A/VSC.app","startedAt":2,"endedAt":60002,"durationMs":60000},
    {"id":"a3","appName":"Safari","appPath":null,"startedAt":5,"endedAt":6,"durationMs":1.4}])");
  test::writeText(d / "coding-sessions.json", R"([{"id":"c1","filePath":"/a.ts","fileName":"a.ts","projectName":null,"language":"TypeScript","startedAt":1,"endedAt":5001,"durationMs":5000}])");
  test::writeText(d / "imported-coding.json", R"([{"date":"2025-01-01","language":"Go","ms":100}])");
  test::writeText(d / "wakatime-import.json", R"({"status":"done","summary":{"days":1,"totalMs":100,"skippedMs":0,"cutoffDate":"2025-02-01","importedAt":5,"topLanguages":[{"language":"Go","ms":100}]}})");
  test::writeText(d / "projects.json", R"([{"id":"p1","name":"P","description":"","createdAt":1,"updatedAt":1}])");
  test::writeText(d / "categories.json", R"([{"id":"c1","projectId":"p1","name":"C","order":0,"createdAt":1,"updatedAt":1}])");
  test::writeText(d / "tasks.json", R"([
    {"id":"k1","categoryId":"c1","parentTaskId":null,"name":"Old done","description":"","images":[],"priority":"low","completed":true,"completedAt":77,"deadline":null,"estimatedMs":null,"accumulatedMs":0,"runningSince":null,"deadlineNotifiedAt":null,"order":0,"createdAt":1,"updatedAt":1},
    {"id":"k2","categoryId":"c1","parentTaskId":"k1","name":"New","description":"","images":[],"priority":"urgent","status":"under_review","statusChangedAt":5,"deadline":null,"estimatedMs":null,"accumulatedMs":0,"runningSince":null,"deadlineNotifiedAt":null,"sprintNumber":null,"linkedTimerId":null,"timerTargetMs":null,"recurrence":{"mode":"daily","calendarMode":"week","daysOfWeek":[],"daysOfMonth":[]},"completionCount":2,"lastCompletedAt":4,"nextDueAt":null,"order":0,"createdAt":1,"updatedAt":1}])");
  test::writeText(d / "countdown-timers.json", R"([{"id":"cd","name":"Tea","durationMs":1000,"remainingMs":1000,"status":"idle","endsAt":null,"createdAt":1,"updatedAt":1}])");
  test::writeText(d / "notes.json", R"([{"id":"n1","title":"Legacy","content":"a\n\nb","images":["i.png"],"createdAt":1,"updatedAt":2}])");
  test::writeText(d / "note-groups.json", R"([{"id":"g1","name":"G","order":0,"createdAt":1,"updatedAt":1}])");
  test::writeText(d / "note-files.json", "[]");
  test::writeText(d / "calendar-events.json", R"([{"id":"e1","calendarId":"local-default","source":"local","title":"Old event","allDay":true,"startMs":0,"endMs":86400000,"createdAt":1,"updatedAt":1}])");
  test::writeText(d / "achievements.json", R"({"timersCreated":1,"tasksCompleted":1,"devToolsMs":60000,"timerUsageMs":3000,"codingMs":5000,"notesCreated":1,"noteCellsCreated":2,"unlocked":{"timers-1":1,"tasks-1":2}})");
  test::writeText(d / "overlay-pins.json", R"(["t:t1"])");
  test::writeText(d / "alarms.json", "  \n");  // blank: treated as missing, like readJsonFile
}

}  // namespace

TEST_CASE("importer: legacy folder imports, verifies and reads back like the TS stores") {
  test::ScratchDir dir("import");
  writeLegacyFolder(dir.path);
  const std::string tasksBefore = test::readText(dir.path / "data" / "tasks.json");
  const auto mtimeBefore = fs::last_write_time(dir.path / "data" / "tasks.json");

  auto result = openIdentityDatabase(dir.path);
  REQUIRE_MESSAGE(result.db, result.error);
  REQUIRE(result.import);
  const auto& r = *result.import;
  CHECK(r.ok);
  CHECK(r.imported);
  CHECK(r.json == r.db);
  CHECK(r.json.rows.at("timerSessions") == 2);
  CHECK(r.json.rows.at("appUsageSessions") == 3);
  CHECK(r.json.rows.at("tasks") == 2);
  CHECK(r.json.rows.at("calendars") == 0);
  CHECK(r.json.rows.at("calendarEvents") == 1);
  CHECK(r.json.rows.at("achievementUnlocks") == 2);
  CHECK(r.json.rows.at("overlayPins") == 1);
  CHECK(r.json.rows.at("alarms") == 0);
  CHECK(r.json.timerSessionMs == 3000);
  CHECK(r.json.appUsageMs == 60002);  // 1 + 60000 + round(1.4)
  CHECK(r.json.codingMs == 5000);

  auto& db = *result.db;
  CHECK(getSettings(db).backgroundGradient == "sunset");
  CHECK((getSettings(db).font == FontChoice::Mono));
  CHECK_FALSE(getSettings(db).language.has_value());
  CHECK(listTimers(db).size() == 1);
  CHECK(listAppUsageSessions(db)[0].appPath == std::nullopt);
  auto tasks = listTasks(db);
  CHECK((tasks[0].status == TaskStatus::Finished));
  CHECK(tasks[0].statusChangedAt == 77);
  CHECK((tasks[1].status == TaskStatus::UnderReview));
  CHECK(tasks[1].recurrence.has_value());
  CHECK_FALSE(listProjects(db)[0].sprintSizeDays.has_value());
  auto notes = listNotes(db);
  REQUIRE(notes[0].blocks.size() == 3);
  CHECK(notes[0].blocks[1].text == "b");
  CHECK_FALSE(listNoteGroups(db)[0].color.has_value());
  CHECK(listCalendars(db).size() == 1);  // bootstrapped on read, not stored
  CHECK(listEvents(db)[0].firedReminders.empty());
  CHECK(getAchievementProgress(db).gamingMs == 0);
  CHECK(getAchievementProgress(db).unlocked.size() == 2);
  CHECK((getWakaTimeImportState(db).status == WakaTimeImportStatus::Done));
  CHECK(getWakaTimeImportState(db).summary->totalMs == 100);
  CHECK(listOverlayPins(db) == std::vector<std::string>{"t:t1"});
  CHECK(listImportedCodingDays(db).size() == 1);

  // JSON files untouched.
  CHECK(test::readText(dir.path / "data" / "tasks.json") == tasksBefore);
  CHECK(fs::last_write_time(dir.path / "data" / "tasks.json") == mtimeBefore);
  CHECK_FALSE(fs::exists(dir.path / "data" / "shiba.db.importing"));

  // A second open uses the database and does not import again.
  result.db.reset();
  auto second = openIdentityDatabase(dir.path);
  REQUIRE(second.db);
  CHECK_FALSE(second.import.has_value());
}

TEST_CASE("importer: a verification mismatch rolls back and leaves no database") {
  test::ScratchDir dir("import-mismatch");
  writeLegacyFolder(dir.path);
  ImportOptions opts;
  opts.beforeVerify = [](Database& db) { db.exec("DELETE FROM app_usage_sessions WHERE id = 'a2'"); };
  auto result = openIdentityDatabase(dir.path, opts);
  CHECK_FALSE(result.db);
  REQUIRE(result.import);
  CHECK_FALSE(result.import->ok);
  CHECK(result.error.find("verification failed") != std::string::npos);
  CHECK(result.error.find("appUsageSessions: json 3 vs db 2") != std::string::npos);
  CHECK(result.error.find("app usage ms") != std::string::npos);
  for (const char* name : {"shiba.db", "shiba.db-wal", "shiba.db-shm", "shiba.db.importing",
                           "shiba.db.importing-wal", "shiba.db.importing-shm"}) {
    CHECK_FALSE(fs::exists(dir.path / "data" / name));
  }
  // The JSON is still there, so a later open imports cleanly.
  auto retry = openIdentityDatabase(dir.path);
  REQUIRE(retry.db);
  CHECK(retry.import->ok);
}

TEST_CASE("importer: a corrupt JSON file fails the import instead of losing data") {
  test::ScratchDir dir("import-corrupt");
  writeLegacyFolder(dir.path);
  test::writeText(dir.path / "data" / "timers.json", "[{\"id\": ");
  auto result = openIdentityDatabase(dir.path);
  CHECK_FALSE(result.db);
  CHECK(result.error.find("timers.json is not valid JSON") != std::string::npos);
  CHECK_FALSE(fs::exists(dir.path / "data" / "shiba.db"));
  // A list file holding an object is rejected too.
  test::writeText(dir.path / "data" / "timers.json", "{}");
  auto again = openIdentityDatabase(dir.path);
  CHECK_FALSE(again.db);
  CHECK(again.error.find("timers.json does not hold a JSON array") != std::string::npos);
}

TEST_CASE("importer: an empty identity folder gets a fresh database") {
  test::ScratchDir dir("import-empty");
  auto result = openIdentityDatabase(dir.path / "accounts" / "new-user");
  REQUIRE(result.db);
  CHECK_FALSE(result.import.has_value());
  CHECK(listTimers(*result.db).empty());
}

// Real-data check: set SHIBA_IMPORT_CHECK_DIR to a COPY of a userData folder.
// Imports the guest folder and every accounts/<id> folder, printing the totals.
TEST_CASE("importer: real-data copy (only with SHIBA_IMPORT_CHECK_DIR)") {
  const char* dirEnv = std::getenv("SHIBA_IMPORT_CHECK_DIR");
  if (!dirEnv || !*dirEnv) return;
  const fs::path userData(dirEnv);
  std::vector<fs::path> roots{userData};
  if (fs::exists(userData / "accounts")) {
    for (const auto& e : fs::directory_iterator(userData / "accounts"))
      if (e.is_directory()) roots.push_back(e.path());
  }
  for (const auto& root : roots) {
    if (!hasLegacyJson(dataDirOf(root))) continue;
    CAPTURE(root.string());
    std::error_code ec;
    for (const char* s : {"", "-wal", "-shm"}) fs::remove(databasePathOf(root).string() + s, ec);
    auto report = importLegacyJson(dataDirOf(root), databasePathOf(root));
    std::cout << "\n== " << root.string() << "\n   ok=" << report.ok << " elapsed=" << report.elapsedMs << " ms";
    if (!report.ok) std::cout << " error=" << report.error;
    std::cout << "\n";
    for (const auto& [k, v] : report.json.rows) std::cout << "   " << k << ": json " << v << " db " << report.db.rows[k] << "\n";
    std::cout << "   timerSessionMs: json " << report.json.timerSessionMs << " db " << report.db.timerSessionMs << "\n"
              << "   appUsageMs:     json " << report.json.appUsageMs << " db " << report.db.appUsageMs << "\n"
              << "   codingMs:       json " << report.json.codingMs << " db " << report.db.codingMs << "\n";
    CHECK(report.ok);
  }
}
