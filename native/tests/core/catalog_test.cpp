// Catalog ports: achievements, recurrence, app categories. Expected values were
// produced by running the TypeScript sources (src/shared/*.ts) under Node.
#include <doctest/doctest.h>

#include "shiba/core/achievements.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/recurrence.hpp"
#include "shiba/core/time_util.hpp"

using namespace shiba;
using namespace shiba::core;

TEST_CASE("achievements: definitions and describeAchievements") {
  const auto& defs = achievementDefs();
  CHECK(defs.size() == 56);
  CHECK(defs.front().id == "timers-1");
  CHECK(defs.back().id == "cells-500");
  CHECK(defs[4].id == "timerusage-10m");
  CHECK(defs[4].threshold == 600000);

  AchievementProgress p;
  p.timersCreated = 5;
  p.tasksCompleted = 12;
  p.devToolsMs = 3 * 3600000;
  p.codingMs = 600000;
  p.noteCellsCreated = 30;
  p.unlocked = {{"timers-1", 111}, {"tasks-10", 222}};
  auto all = describeAchievements(p);
  REQUIRE(all.size() == defs.size());
  auto get = [&](const std::string& id) {
    for (const auto& s : all)
      if (s.id == id) return s;
    FAIL("missing " << id);
    return AchievementSummary{};
  };
  CHECK(get("timers-5").progress == doctest::Approx(1));
  CHECK(get("timers-15").progress == doctest::Approx(1.0 / 3.0));
  CHECK(get("tasks-10").current == 12);
  CHECK(get("tasks-10").unlockedAt == 222);
  CHECK(get("devtools-5h").progress == doctest::Approx(0.6));
  CHECK(get("coding-10m").progress == doctest::Approx(1));
  CHECK(get("cells-50").progress == doctest::Approx(0.6));
  CHECK_FALSE(get("timers-5").unlockedAt.has_value());
  CHECK(achievementCurrentFor(p, AchievementCategory::Devtools) == 3 * 3600000);
}

TEST_CASE("recurrence: validity, describe, next due") {
  CHECK_FALSE(isRecurrenceValid(std::nullopt));
  CHECK(isRecurrenceValid(emptyRecurrence(RecurrenceMode::Monthly)));
  CHECK_FALSE(isRecurrenceValid(emptyRecurrence(RecurrenceMode::Custom)));
  Recurrence monthDays{RecurrenceMode::Custom, RecurrenceCalendarMode::Month, {}, {15, 1}};
  CHECK(isRecurrenceValid(monthDays));

  CHECK(describeRecurrence(emptyRecurrence(RecurrenceMode::Daily)) == "Daily");
  CHECK(describeRecurrence(emptyRecurrence(RecurrenceMode::Biweekly)) == "Every 2 weeks");
  CHECK(describeRecurrence({RecurrenceMode::Custom, RecurrenceCalendarMode::Week, {5, 1, 3}, {}}) ==
        "Mon \xC2\xB7 Wed \xC2\xB7 Fri");
  CHECK(describeRecurrence({RecurrenceMode::Custom, RecurrenceCalendarMode::Week, {0, 1, 2, 3, 4, 5, 6}, {}}) ==
        "Every day");
  CHECK(describeRecurrence(monthDays) == "Day 1, 15");
  CHECK(describeRecurrence({RecurrenceMode::Custom, RecurrenceCalendarMode::Month, {}, {}}) == "Custom");

  const int64_t day = 24LL * 3600000;
  const TimeMs completed = fromLocal(2026, 0, 7, 15, 20);  // Wed 7 Jan 2026 15:20 local
  CHECK(computeNextDueAt(emptyRecurrence(RecurrenceMode::Daily), completed) == completed + day - kRecurrenceToleranceMs);
  CHECK(computeNextDueAt(emptyRecurrence(RecurrenceMode::Monthly), completed) ==
        completed + 30 * day - kRecurrenceToleranceMs);
  // Custom weekdays: next matching local midnight strictly after the completion day.
  Recurrence monFri{RecurrenceMode::Custom, RecurrenceCalendarMode::Week, {1, 5}, {}};
  CHECK(computeNextDueAt(monFri, completed) == fromLocal(2026, 0, 9) - kRecurrenceToleranceMs);  // Friday
  Recurrence wed{RecurrenceMode::Custom, RecurrenceCalendarMode::Week, {3}, {}};
  CHECK(computeNextDueAt(wed, completed) == fromLocal(2026, 0, 14) - kRecurrenceToleranceMs);  // a week later
  // Custom month days: the 1st and 15th -> 15 Jan.
  CHECK(computeNextDueAt(monthDays, completed) == fromLocal(2026, 0, 15) - kRecurrenceToleranceMs);
  // Day 31 skips months without one (31 Jan -> 31 Mar when completed on 31 Jan).
  Recurrence d31{RecurrenceMode::Custom, RecurrenceCalendarMode::Month, {}, {31}};
  CHECK(computeNextDueAt(d31, fromLocal(2026, 0, 31, 9)) == fromLocal(2026, 2, 31) - kRecurrenceToleranceMs);
}

TEST_CASE("app categories: explicit map, games catalogue, dev tools") {
  struct Row {
    const char* name;
    const char* explicitCat;  // nullptr = null
    const char* known;
    bool dev;
    bool game;
    const char* match;  // "devtools/VS Code" or nullptr
  };
  // Output of src/shared/appCategories.ts + appLeaderboardCatalog.ts for these names.
  const Row rows[] = {
      {"Visual Studio Code", "Developer Tools", "Developer Tools", true, false, "devtools/VS Code"},
      {"  Code  ", "Developer Tools", "Developer Tools", true, false, "devtools/VS Code"},
      {"Xcode", "Developer Tools", "Developer Tools", true, false, "devtools/Xcode"},
      {"Safari", "Web Browser", "Web Browser", false, false, nullptr},
      {"League of Legends", nullptr, "Games", false, true, "games/League of Legends"},
      {"LeagueClient", nullptr, "Games", false, true, "games/League of Legends"},
      {"Roblox Studio", "Developer Tools", "Developer Tools", true, false, "devtools/Roblox Studio"},
      {"RobloxPlayer", nullptr, "Games", false, true, "games/Roblox"},
      {"Roblox", nullptr, "Games", false, true, "games/Roblox"},
      {"Minecraft Launcher", nullptr, "Games", false, true, "games/Minecraft"},
      {"Google Chrome", "Web Browser", "Web Browser", false, false, nullptr},
      {"Steam", "Games", "Games", false, true, "games/Steam"},
      {"iTerm2", "Developer Tools", "Developer Tools", true, false, "devtools/Terminal"},
      {"Valorant", nullptr, "Games", false, true, "games/Valorant"},
      {"Counter-Strike 2", nullptr, "Games", false, true, "games/Counter-Strike 2"},
      {"Notion", "Productivity", "Productivity", false, false, nullptr},
      {"Finder", "Utilities", "Utilities", false, false, nullptr},
      {"my vscode fork", nullptr, nullptr, false, false, "devtools/VS Code"},
      {"Sublime Text 4", nullptr, nullptr, false, false, "devtools/Sublime Text"},
      {"Unknown App", nullptr, nullptr, false, false, nullptr},
      {"", nullptr, nullptr, false, false, nullptr},
      {"Docker Desktop", "Developer Tools", "Developer Tools", true, false, "devtools/Docker"},
      {"Overwatch", nullptr, "Games", false, true, "games/Overwatch 2"},
      {"Code - Insiders", nullptr, nullptr, false, false, "devtools/VS Code"},
      {"GTA V", nullptr, "Games", false, true, "games/Grand Theft Auto V"},
      {"Warp", "Developer Tools", "Developer Tools", true, false, "devtools/Terminal"},
  };
  for (const auto& r : rows) {
    CAPTURE(r.name);
    auto ex = lookupExplicitCategory(r.name);
    CHECK(ex.has_value() == (r.explicitCat != nullptr));
    if (ex && r.explicitCat) CHECK(*ex == r.explicitCat);
    auto known = lookupKnownCategory(r.name);
    CHECK(known.has_value() == (r.known != nullptr));
    if (known && r.known) CHECK(*known == r.known);
    CHECK(isDevToolsApp(r.name) == r.dev);
    CHECK(isGameApp(r.name) == r.game);
    auto m = matchAppToItem(r.name);
    CHECK(m.has_value() == (r.match != nullptr));
    if (m && r.match) CHECK(std::string(toString(m->category)) + "/" + m->item == r.match);
  }
  CHECK((categoryForItem("VS Code") == AppLeaderboardCategory::Devtools));
  CHECK((categoryForItem("Steam") == AppLeaderboardCategory::Games));
  CHECK_FALSE(categoryForItem("Nope").has_value());
}
