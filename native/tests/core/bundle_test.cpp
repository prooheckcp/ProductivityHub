// DataBundle export/import, byte-compatible with the Electron app's
// JSON.stringify(buildBundle(), null, 2). tests/core/data/ts-export-bundle.json
// was written by Node with the key order the TypeScript stores create.
#include <doctest/doctest.h>

#include "core_data_support.hpp"
#include "shiba/core/bundle.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"

using namespace shiba;
using namespace shiba::core;
namespace fs = std::filesystem;

namespace {

std::string fixture() { return test::readText(fs::path(SHIBA_TEST_DATA_DIR) / "core" / "data" / "ts-export-bundle.json"); }

DataBundle complete(const PartialDataBundle& p) {
  DataBundle b;
  b.exportedAt = p.exportedAt.value_or(0);
  b.settings = p.settings.value_or(AppSettings{});
  b.timers = p.timers.value_or(std::vector<Timer>{});
  b.timerSessions = p.timerSessions.value_or(std::vector<TimerSession>{});
  b.appUsageSessions = p.appUsageSessions.value_or(std::vector<AppUsageSession>{});
  b.projects = p.projects.value_or(std::vector<Project>{});
  b.categories = p.categories.value_or(std::vector<Category>{});
  b.tasks = p.tasks.value_or(std::vector<Task>{});
  b.achievements = p.achievements.value_or(AchievementProgress{});
  b.alarms = p.alarms.value_or(std::vector<Alarm>{});
  b.countdownTimers = p.countdownTimers.value_or(std::vector<CountdownTimer>{});
  b.codingSessions = p.codingSessions.value_or(std::vector<CodingSession>{});
  b.importedCodingDays = p.importedCodingDays.value_or(std::vector<ImportedCodingDay>{});
  b.notes = p.notes.value_or(std::vector<Note>{});
  b.noteGroups = p.noteGroups.value_or(std::vector<NoteGroup>{});
  b.noteFiles = p.noteFiles.value_or(std::vector<NoteFile>{});
  b.calendars = p.calendars.value_or(std::vector<CalendarCollection>{});
  b.calendarEvents = p.calendarEvents.value_or(std::vector<CalendarEvent>{});
  return b;
}

}  // namespace

TEST_CASE("bundle: an Electron export parses and re-serialises byte for byte") {
  const std::string text = fixture();
  REQUIRE_FALSE(text.empty());
  std::string err;
  auto partial = parseBundle(text, &err);
  REQUIRE_MESSAGE(partial, err);
  CHECK(partial->timers->size() == 2);
  CHECK(partial->notes->at(0).blocks.size() == 6);
  CHECK(serializeBundle(complete(*partial)) == text);
}

TEST_CASE("bundle: restore into a database and export again gives the same bytes") {
  test::ScratchDir dir("bundle");
  auto db = test::openTestDb(dir.path);
  const std::string text = fixture();
  auto partial = parseBundle(text);
  REQUIRE(partial);
  REQUIRE(restoreBundle(*db, *partial));
  test::FixedNow clock(*partial->exportedAt);
  CHECK(serializeBundle(buildBundle(*db)) == text);

  // ...and through a file.
  REQUIRE(exportDataToFile(*db, dir.path / "out.json"));
  CHECK(test::readText(dir.path / "out.json") == text);
  test::ScratchDir dir2("bundle-import");
  auto db2 = test::openTestDb(dir2.path);
  REQUIRE(importDataFromFile(*db2, dir.path / "out.json"));
  CHECK(serializeBundle(buildBundle(*db2)) == text);
  CHECK(defaultExportFileName(*partial->exportedAt) == "shiba-tracker-export-2025-12-06.json");
}

TEST_CASE("bundle: restoreBundle follows dataTransfer.ts for partial bundles") {
  test::ScratchDir dir("bundle-partial");
  auto db = test::openTestDb(dir.path);
  createTimer(*db, {"will be replaced", "", std::nullopt});
  updateSettings(*db, AppSettingsPatch{std::string("ocean")});
  recordTimerCreated(*db);
  createLocalCalendar(*db, "Keep me?", "rose");

  // Only settings + a Google calendar: timers/sessions/app usage/to-do are
  // still replaced (with empty lists); achievements and calendars only when present.
  auto partial = parseBundle(R"({"settings":{"backgroundGradient":"forest"},
    "calendars":[{"id":"google:x","source":"google","name":"G"}],
    "calendarEvents":[{"id":"e","calendarId":"google:x","source":"google","title":"G"},
                      {"id":"l","calendarId":"local-default","source":"local","title":"L"}]})");
  REQUIRE(partial);
  RestoreOptions skip;
  skip.skipSettings = true;
  REQUIRE(restoreBundle(*db, *partial, skip));
  CHECK(listTimers(*db).empty());
  CHECK(getSettings(*db).backgroundGradient == "ocean");  // skipped
  CHECK(getAchievementProgress(*db).timersCreated == 1);  // not in bundle: kept
  auto events = listEvents(*db);
  REQUIRE(events.size() == 1);  // Google rows dropped
  CHECK(events[0].id == "l");
  CHECK(listCalendars(*db).size() == 1);  // only the bootstrapped default remains

  REQUIRE(restoreBundle(*db, *partial));
  CHECK(getSettings(*db).backgroundGradient == "forest");

  // Cloud restore: machine-only settings stay, synced ones apply.
  updateSettings(*db, AppSettingsPatch{std::nullopt, std::nullopt, std::nullopt, true, false});
  auto cloud = parseBundle(R"({"settings":{"backgroundGradient":"midnight","font":"serif","launchAtLogin":false,"showTimerOverlay":true,"language":"es","textColor":null}})");
  REQUIRE(restoreSyncedBundle(*db, dir.path, *cloud));
  auto s = getSettings(*db);
  CHECK(s.backgroundGradient == "midnight");
  CHECK((s.font == FontChoice::Serif));
  CHECK(s.language == "es");
  CHECK(s.launchAtLogin);
  CHECK_FALSE(s.showTimerOverlay);
  CHECK(fs::exists(dir.path / "backups"));
}

TEST_CASE("bundle: backups keep the ten newest") {
  test::ScratchDir dir("bundle-backups");
  auto db = test::openTestDb(dir.path);
  for (int i = 0; i < 12; ++i) fs::create_directories(dir.path / "backups" / ("2020-01-01T00-00-0" + std::to_string(i)));
  REQUIRE(backupCurrentData(*db, dir.path, "test"));
  int n = 0;
  bool newestKept = false;
  for (const auto& e : fs::directory_iterator(dir.path / "backups")) {
    ++n;
    if (fs::exists(e.path() / "shiba.db")) newestKept = true;
  }
  CHECK(n == 10);
  CHECK(newestKept);
}
