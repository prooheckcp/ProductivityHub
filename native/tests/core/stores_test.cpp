// Store CRUD, checked against the behaviour of src/main/store/*.ts.
#include <doctest/doctest.h>

#include "core_data_support.hpp"
#include "shiba/core/recurrence.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"

using namespace shiba;
using namespace shiba::core;

namespace {
constexpr TimeMs kT0 = 1765000000000;  // 2025-12-06
constexpr int64_t kHour = 3600000;
}  // namespace

TEST_CASE("timers store: create/start/pause/reset/manual with sessions and achievements") {
  test::ScratchDir dir("timers");
  auto db = test::openTestDb(dir.path);
  REQUIRE(db);
  test::FixedNow clock(kT0);
  test::EventCapture changed(topics::kTimersChanged);
  test::EventCapture unlocked(topics::kAchievementsUnlocked);

  auto t = createTimer(*db, {"   ", "  desc  ", std::nullopt});
  REQUIRE(t);
  CHECK(t->name == "Untitled timer");
  CHECK(t->description == "desc");
  CHECK(changed.count() == 1);
  CHECK(listTimers(*db).size() == 1);

  CHECK(updateTimer(*db, t->id, {"Focus", "", "img.png"})->name == "Focus");
  CHECK(updateTimer(*db, t->id, {"  ", "x", std::nullopt})->name == "Focus");  // blank keeps old name
  CHECK_FALSE(updateTimer(*db, "missing", {"a", "", std::nullopt}).has_value());

  auto started = startTimer(*db, t->id);
  CHECK(started->runningSince == kT0);
  clock.set(kT0 + 11 * 60 * 1000);
  auto paused = pauseTimer(*db, t->id);
  REQUIRE(paused);
  CHECK_FALSE(paused->runningSince.has_value());
  CHECK(paused->accumulatedMs == 11 * 60 * 1000);
  auto sessions = listTimerSessions(*db);
  REQUIRE(sessions.size() == 1);
  CHECK(sessions[0].timerName == "Focus");
  CHECK(sessions[0].durationMs == 11 * 60 * 1000);
  // 11 minutes of timer use unlocks "timerusage-10m".
  CHECK(getAchievementProgress(*db).timerUsageMs == 11 * 60 * 1000);
  REQUIRE(unlocked.count() == 1);
  CHECK(unlocked.payloads[0] == nlohmann::json::array({"timerusage-10m"}));

  // Pausing again logs nothing.
  pauseTimer(*db, t->id);
  CHECK(listTimerSessions(*db).size() == 1);

  CHECK(setManualTime(*db, t->id, -50)->accumulatedMs == 0);
  CHECK(setManualTime(*db, t->id, 5000)->accumulatedMs == 5000);
  auto reset = resetTimer(*db, t->id);
  CHECK(reset->accumulatedMs == 0);
  CHECK(reset->lastResetAt == kT0 + 11 * 60 * 1000);

  CHECK(listTimerSessionsInRange(*db, kT0 + 1, kT0 + 2).size() == 1);
  CHECK(listTimerSessionsInRange(*db, kT0 + 11 * 60 * 1000, kT0 + 12 * 60 * 1000).empty());
  CHECK(listTimerSessionsForTimer(*db, t->id).size() == 1);

  CHECK(deleteTimer(*db, t->id));
  CHECK(listTimers(*db).empty());
  CHECK(listTimerSessions(*db).size() == 1);  // sessions outlive their timer
}

TEST_CASE("timers store: pausing finishes linked tasks (checkTimerLinkedTasks)") {
  test::ScratchDir dir("timer-link");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  auto timer = createTimer(*db, {"T", "", std::nullopt});
  auto project = createProject(*db, {"P", "", std::nullopt, std::nullopt, std::nullopt});
  auto cat = createCategory(*db, project->id, {"C"});
  TaskFormInput in;
  in.name = "linked";
  in.linkedTimerId = timer->id;
  in.timerTargetMs = kHour;
  in.recurrence = Recurrence{RecurrenceMode::Daily, RecurrenceCalendarMode::Week, {}, {}};
  auto task = createTask(*db, cat->id, std::nullopt, in);
  REQUIRE(task);
  startTimer(*db, timer->id);
  clock.set(kT0 + kHour);
  test::EventCapture todo(topics::kTodoChanged);
  pauseTimer(*db, timer->id);
  auto after = listTasks(*db)[0];
  CHECK((after.status == TaskStatus::Finished));
  CHECK(after.completionCount == 1);
  CHECK(after.nextDueAt == kT0 + kHour + 24 * kHour - kRecurrenceToleranceMs);
  CHECK(getAchievementProgress(*db).tasksCompleted == 1);
  CHECK(todo.count() == 1);
}

TEST_CASE("app usage store: append credits devtools and games, range queries") {
  test::ScratchDir dir("app-usage");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  test::EventCapture changed(topics::kAppUsageChanged);
  CHECK(appendAppUsageSession(*db, {"1", "Visual Studio Code", "/A/VSC.app", kT0, kT0 + kHour, kHour}));
  CHECK(appendAppUsageSession(*db, {"2", "League of Legends", std::nullopt, kT0 + kHour, kT0 + 3 * kHour, 2 * kHour}));
  CHECK(appendAppUsageSession(*db, {"3", "Safari", std::nullopt, kT0 + 3 * kHour, kT0 + 4 * kHour, kHour}));
  CHECK(changed.count() == 3);
  auto p = getAchievementProgress(*db);
  CHECK(p.devToolsMs == kHour);
  CHECK(p.gamingMs == 2 * kHour);
  CHECK(p.unlocked.count("devtools-1h") == 1);
  CHECK(p.unlocked.count("games-1h") == 1);
  CHECK(listAppUsageSessions(*db).size() == 3);
  CHECK(listAppUsageSessions(*db)[1].appName == "League of Legends");
  CHECK(listAppUsageSessionsInRange(*db, kT0 + kHour + 1, kT0 + kHour + 2).size() == 1);
  CHECK(listAppUsageSessionsInRange(*db, kT0, kT0 + 4 * kHour).size() == 3);
  CHECK(listAppUsageSessionsForApp(*db, "Safari").size() == 1);
  CHECK(restoreAppUsageSessions(*db, {}));
  CHECK(listAppUsageSessions(*db).empty());
}

TEST_CASE("code sessions + imported coding stores") {
  test::ScratchDir dir("code");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  CHECK(appendCodingSession(*db, {"c", "/a.ts", "a.ts", "proj", "TypeScript", kT0, kT0 + 600000, 600000}));
  CHECK(getAchievementProgress(*db).codingMs == 600000);
  CHECK(listCodingSessionsForLanguage(*db, "TypeScript").size() == 1);
  CHECK(listCodingSessionsInRange(*db, kT0, kT0 + 1).size() == 1);
  CHECK(resetCodingSessions(*db));
  CHECK(listCodingSessions(*db).empty());
  CHECK(resetCodingProgress(*db));
  auto p = getAchievementProgress(*db);
  CHECK(p.codingMs == 0);
  CHECK(p.unlocked.count("coding-10m") == 1);  // never revoked

  CHECK((getWakaTimeImportState(*db).status == WakaTimeImportStatus::Idle));
  WakaTimeImportState st;
  st.status = WakaTimeImportStatus::Error;
  st.message = "rate limited";
  CHECK(setWakaTimeImportState(*db, st));
  CHECK(getWakaTimeImportState(*db).message == "rate limited");
  CHECK(replaceImportedCodingDays(*db, {{"2026-01-01", "Go", 5}, {"2026-01-02", "Rust", 6}}));
  auto days = listImportedCodingDays(*db);
  REQUIRE(days.size() == 2);
  CHECK(days[1].language == "Rust");
}

TEST_CASE("todo store: projects, categories, tasks, cascades, status and recurrence") {
  test::ScratchDir dir("todo");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  auto p = createProject(*db, {"  ", " d ", std::nullopt, 14, kT0});
  CHECK(p->name == "Untitled project");
  CHECK(p->description == "d");
  CHECK(updateProject(*db, p->id, {"Thesis", "", "i.png", std::nullopt, std::nullopt})->imagePath == "i.png");
  auto c1 = createCategory(*db, p->id, {"Backlog"});
  auto c2 = createCategory(*db, p->id, {""});
  CHECK(c1->order == 0);
  CHECK(c2->order == 1);
  CHECK(c2->name == "Untitled category");
  CHECK(listCategories(*db, p->id).size() == 2);
  CHECK(listCategories(*db, std::string()).size() == 2);  // '' is falsy: all

  TaskFormInput in;
  in.name = " Parent ";
  in.description = " kept as is ";
  in.priority = TaskPriority::High;
  in.deadline = kT0 + kHour;
  in.recurrence = Recurrence{RecurrenceMode::Custom, RecurrenceCalendarMode::Week, {}, {}};  // invalid: no days
  auto parent = createTask(*db, c1->id, std::nullopt, in);
  CHECK(parent->name == "Parent");
  CHECK(parent->description == " kept as is ");
  CHECK_FALSE(parent->recurrence.has_value());
  CHECK(parent->order == 0);
  auto child = createTask(*db, c1->id, parent->id, {"Child"});
  auto grandchild = createTask(*db, c1->id, child->id, {"Grandchild"});
  auto sibling = createTask(*db, c1->id, std::nullopt, {"Sibling"});
  CHECK(child->order == 0);
  CHECK(sibling->order == 1);

  // Status: finishing folds running time, recurrence schedules the reset.
  TaskFormInput upd = in;
  upd.recurrence = Recurrence{RecurrenceMode::Weekly, RecurrenceCalendarMode::Week, {}, {}};
  upd.deadline = std::nullopt;
  markTaskDeadlineNotified(*db, parent->id);
  auto updated = updateTask(*db, parent->id, upd);
  CHECK_FALSE(updated->deadlineNotifiedAt.has_value());
  CHECK(updated->recurrence.has_value());
  startTask(*db, parent->id);
  clock.set(kT0 + 1000);
  auto r = setTaskStatus(*db, parent->id, TaskStatus::Finished);
  REQUIRE(r);
  CHECK(r->changed);
  CHECK(r->task.accumulatedMs == 1000);
  CHECK(r->task.completionCount == 1);
  CHECK(r->task.nextDueAt == kT0 + 1000 + 7 * 24 * kHour - kRecurrenceToleranceMs);
  auto again = setTaskStatus(*db, parent->id, TaskStatus::Finished);
  CHECK_FALSE(again->changed);
  CHECK(again->task.completionCount == 1);
  auto back = setTaskStatus(*db, parent->id, TaskStatus::InProgress);
  CHECK(back->changed);
  CHECK_FALSE(back->task.nextDueAt.has_value());
  auto reset = resetRecurringTask(*db, parent->id);
  CHECK((reset->status == TaskStatus::Todo));
  CHECK_FALSE(resetRecurringTask(*db, "nope").has_value());
  CHECK(pauseTask(*db, parent->id)->runningSince == std::nullopt);

  // Cascade delete of subtasks at any depth.
  CHECK(deleteTask(*db, parent->id));
  auto left = listTasks(*db);
  REQUIRE(left.size() == 1);
  CHECK(left[0].id == sibling->id);
  (void)grandchild;

  CHECK(deleteCategory(*db, c1->id));
  CHECK(listTasks(*db).empty());
  createTask(*db, c2->id, std::nullopt, {"x"});
  CHECK(deleteProject(*db, p->id));
  CHECK(listProjects(*db).empty());
  CHECK(listCategories(*db).empty());
  CHECK(listTasks(*db).empty());
}

TEST_CASE("clock store: alarms and countdown timers") {
  test::ScratchDir dir("clock");
  auto db = test::openTestDb(dir.path);
  const TimeMs at730 = fromLocal(2026, 0, 5, 7, 30);  // Monday 5 Jan 2026, 07:30 local
  test::FixedNow clock(at730);
  auto once = createAlarm(*db, {"", 7, 30, AlarmRepeat::Once, {}, true});
  CHECK(once->name == "Alarm");
  auto weekly = createAlarm(*db, {"Gym", 7, 30, AlarmRepeat::Weekly, {2}, true});  // Tuesdays only
  auto due = findDueAlarms(*db, at730 + 5000);
  REQUIRE(due.size() == 1);
  CHECK(due[0].id == once->id);
  CHECK(markAlarmTriggered(*db, once->id));
  CHECK_FALSE(listAlarms(*db)[0].enabled);  // one-time alarms disable themselves
  CHECK(findDueAlarms(*db, at730 + 10000).empty());
  CHECK(findDueAlarms(*db, fromLocal(2026, 0, 6, 7, 30)).size() == 1);  // Tuesday: weekly one
  CHECK(updateAlarm(*db, weekly->id, {" ", 8, 0, AlarmRepeat::Weekly, {}, false})->name == "Gym");
  CHECK(deleteAlarm(*db, weekly->id));
  CHECK(listAlarms(*db).size() == 1);

  auto cd = createCountdownTimer(*db, {"Tea", 10});
  CHECK(cd->durationMs == 1000);  // minimum 1 s
  auto running = startCountdownTimer(*db, cd->id);
  CHECK((running->status == CountdownTimerStatus::Running));
  CHECK(running->endsAt == at730 + 1000);
  clock.set(at730 + 400);
  auto paused = pauseCountdownTimer(*db, cd->id);
  CHECK(paused->remainingMs == 600);
  CHECK_FALSE(paused->endsAt.has_value());
  startCountdownTimer(*db, cd->id);
  CHECK(finalizeExpiredCountdownTimers(*db, at730 + 900).empty());
  auto finished = finalizeExpiredCountdownTimers(*db, at730 + 1000);
  REQUIRE(finished.size() == 1);
  CHECK((finished[0].status == CountdownTimerStatus::Finished));
  CHECK(finished[0].remainingMs == 0);
  auto restarted = restartCountdownTimer(*db, cd->id);
  CHECK(restarted->remainingMs == 1000);
  CHECK((restarted->status == CountdownTimerStatus::Idle));
  CHECK(deleteCountdownTimer(*db, cd->id));
  CHECK(listCountdownTimers(*db).empty());
}

TEST_CASE("notes store: notes, groups, files, moves") {
  test::ScratchDir dir("notes");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  auto g = createNoteGroup(*db, {"", "blue"});
  CHECK(g->name == "Untitled group");
  CHECK(g->order == 0);
  auto g2 = createNoteGroup(*db, {"Second", std::nullopt});
  CHECK(g2->order == 1);
  NoteBlock img;
  img.id = "b1";
  img.type = NoteBlockType::Image;
  img.path = "images/a.png";
  NoteBlock audio;
  audio.id = "b2";
  audio.type = NoteBlockType::Audio;
  audio.path = "att/a.m4a";
  auto a = createNote(*db, {"A", std::nullopt, g->id, {img, audio}});
  auto b = createNote(*db, {"B", std::nullopt, g->id, {}});
  auto loose = createNote(*db, {"", "red", std::nullopt, {}});
  CHECK(loose->title == "Untitled note");
  CHECK(b->order == 1);
  CHECK(loose->order == 0);
  CHECK(noteFilePaths(*a) == std::vector<std::string>{"images/a.png"});

  // Move B to the front of its group.
  auto moved = moveNote(*db, b->id, g->id, -5);
  REQUIRE(moved);
  auto notes = listNotes(*db);
  CHECK(notes[0].order == 1);  // A
  CHECK(notes[1].order == 0);  // B
  // Move loose note into the group at the end.
  moveNote(*db, loose->id, g->id, 99);
  CHECK(listNotes(*db)[2].order == 2);
  CHECK_FALSE(moveNote(*db, "missing", std::nullopt, 0).has_value());

  auto f1 = createNoteFile(*db, {"scan.png", "images/s.png", NoteFileKind::Image, std::nullopt, a->id});
  auto f2 = createNoteFile(*db, {"", "att/x.pdf", NoteFileKind::Pdf, g->id, std::nullopt});
  CHECK(f2->name == "Untitled file");
  CHECK(updateNoteFile(*db, f2->id, " doc.pdf ")->name == "doc.pdf");
  auto movedFiles = moveNoteFile(*db, f1->id, {g->id, std::nullopt}, 0);
  REQUIRE(movedFiles);
  CHECK(listNoteFiles(*db)[0].order == 0);
  CHECK(listNoteFiles(*db)[1].order == 1);
  moveNoteFile(*db, f1->id, {std::nullopt, a->id}, 0);

  CHECK(deleteNote(*db, a->id) == std::vector<std::string>{"images/s.png"});
  CHECK(listNoteFiles(*db).size() == 1);

  CHECK(deleteNoteGroup(*db, g->id));
  for (const auto& n : listNotes(*db)) CHECK_FALSE(n.groupId.has_value());
  CHECK_FALSE(listNoteFiles(*db)[0].groupId.has_value());
  auto del = deleteNoteFile(*db, f2->id);
  REQUIRE(del);
  CHECK((del->kind == NoteFileKind::Pdf));
  CHECK_FALSE(deleteNoteFile(*db, f2->id).has_value());
  CHECK(listNoteGroups(*db).size() == 1);
  CHECK(updateNoteGroup(*db, g2->id, {"Renamed", "green"})->color == "green");
}

TEST_CASE("calendar store: default calendar, events, moves, reminders, Google sync") {
  test::ScratchDir dir("calendar");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  auto cals = listCalendars(*db);
  REQUIRE(cals.size() == 1);
  CHECK(cals[0].id == kLocalCalendarId);
  CHECK(cals[0].name == "My Calendar");
  std::string err;
  CHECK_FALSE(deleteLocalCalendar(*db, kLocalCalendarId, &err));
  CHECK(err == "The default calendar cannot be deleted");

  auto work = createLocalCalendar(*db, " Work ", "rose");
  CHECK(work->order == 1);  // counts the bootstrapped default calendar
  CHECK(listCalendars(*db).size() == 2);
  CHECK(updateCalendar(*db, work->id, {"Job", std::nullopt, false})->visible == false);

  CalendarEventFormInput in;
  in.calendarId = work->id;
  in.title = " ";
  in.startMs = fromLocal(2026, 0, 7, 10);  // Wednesday
  in.endMs = in.startMs - 5;               // clamped to start
  in.reminderMinutes = {10, 5, 10};
  in.taskIds = {"b", "a", "b"};
  in.recurrence = CalendarRecurrence{CalendarRecurrenceFreq::Weekly, 1, {3}, 0, std::nullopt};
  auto ev = createEvent(*db, in, &err);
  REQUIRE(ev);
  CHECK(ev->title == "Untitled event");
  CHECK(ev->endMs == ev->startMs);
  CHECK(ev->reminderMinutes == std::vector<int>{5, 10});
  CHECK(ev->taskIds == std::vector<std::string>{"b", "a"});
  CHECK_FALSE(ev->pendingSync);

  in.calendarId = "nope";
  CHECK_FALSE(createEvent(*db, in, &err).has_value());
  CHECK(err == "Calendar not found: nope");

  // Reminders: TTL pruning and dedupe.
  CHECK(markReminderFired(*db, ev->id, kT0, 5));
  CHECK(markReminderFired(*db, ev->id, kT0, 5));
  CHECK(markReminderFired(*db, ev->id, kT0 - 4 * 24 * kHour, 10));  // older than 3 days: dropped
  CHECK(findEvent(*db, ev->id)->firedReminders == std::vector<std::string>{reminderKey(kT0, 5)});

  // Dragging a weekly series one day later shifts its weekday (Wed -> Thu).
  auto moved = moveEvent(*db, ev->id, fromLocal(2026, 0, 8, 11), fromLocal(2026, 0, 8, 12));
  CHECK(moved->recurrence->daysOfWeek == std::vector<int>{4});
  CHECK(moved->firedReminders.empty());

  // Google calendars and sync.
  auto gcals = replaceGoogleCalendars(*db, {{"me@x", "Me", "blue", false, true}, {"ro@x", "Holidays", "red", true, false}});
  CHECK(gcals.size() == 4);
  CHECK(gcals.back().id == "google:ro@x");
  const std::string gid = googleCollectionId("me@x");
  GoogleEventInstance a;
  a.googleEventId = "ga";
  a.title = "A";
  a.startMs = kT0;
  a.endMs = kT0 + kHour;
  GoogleEventInstance b = a;
  b.googleEventId = "gb";
  b.title = "B";
  CHECK(applyGoogleSync(*db, gid, {a, b}, kT0 - kHour, kT0 + 10 * kHour));
  CHECK(listEvents(*db).size() == 3);
  // Second sync: A renamed, B gone upstream.
  a.title = "A2";
  CHECK(applyGoogleSync(*db, gid, {a}, kT0 - kHour, kT0 + 10 * kHour));
  auto events = listEvents(*db);
  REQUIRE(events.size() == 2);
  CHECK(events[1].title == "A2");
  CHECK((events[1].source == CalendarSource::Google));

  in.calendarId = googleCollectionId("ro@x");
  CHECK_FALSE(createEvent(*db, in, &err).has_value());
  CHECK(err == "Calendar is read-only: Holidays");
  in.calendarId = gid;
  auto pending = createEvent(*db, in);
  CHECK(pending->pendingSync);
  CHECK(listPendingSyncEvents(*db).size() == 1);
  CHECK(markEventSynced(*db, pending->id, "gp", kT0));
  CHECK(listPendingSyncEvents(*db).empty());

  // Unsubscribed upstream: calendar and its events go.
  replaceGoogleCalendars(*db, {{"ro@x", "Holidays", "red", true, false}});
  CHECK(listEvents(*db).size() == 1);

  setStoredGoogleState(*db, {std::optional<std::string>("me@x"), std::nullopt});
  CHECK(getStoredGoogleState(*db).account == "me@x");
  CHECK(clearGoogleCalendarData(*db));
  CHECK_FALSE(getStoredGoogleState(*db).account.has_value());
  CHECK(listCalendars(*db).size() == 2);

  CHECK(deleteLocalCalendar(*db, work->id));
  CHECK(listEvents(*db).empty());
}

TEST_CASE("settings and overlay pins stores") {
  test::ScratchDir dir("settings");
  auto db = test::openTestDb(dir.path);
  test::EventCapture changed(topics::kSettingsChanged);
  auto s = getSettings(*db);
  CHECK(s.backgroundGradient == "indigo");
  CHECK_FALSE(s.language.has_value());
  AppSettingsPatch patch;
  patch.language = std::optional<std::string>("ja");
  patch.font = FontChoice::Serif;
  auto merged = updateSettings(*db, patch);
  CHECK(merged.language == "ja");
  CHECK((merged.font == FontChoice::Serif));
  CHECK(merged.showTimerOverlay);
  AppSettingsPatch clear;
  clear.language = std::optional<std::string>();
  CHECK_FALSE(updateSettings(*db, clear).language.has_value());
  CHECK((getSettings(*db).font == FontChoice::Serif));
  CHECK(changed.count() == 2);

  CHECK(setOverlayPin(*db, "t:1", true) == std::vector<std::string>{"t:1"});
  CHECK(setOverlayPin(*db, "c:2", true) == std::vector<std::string>{"t:1", "c:2"});
  CHECK(setOverlayPin(*db, "t:1", true) == std::vector<std::string>{"t:1", "c:2"});
  CHECK(setOverlayPin(*db, "t:1", false) == std::vector<std::string>{"c:2"});
  CHECK(removeOverlayPin(*db, "c:2"));
  CHECK(listOverlayPins(*db).empty());
}

TEST_CASE("achievements store: counters, unlocks, uncomplete, restore") {
  test::ScratchDir dir("achievements");
  auto db = test::openTestDb(dir.path);
  test::FixedNow clock(kT0);
  test::EventCapture unlocked(topics::kAchievementsUnlocked);
  for (int i = 0; i < 5; ++i) recordTimerCreated(*db);
  auto p = getAchievementProgress(*db);
  CHECK(p.timersCreated == 5);
  CHECK(p.unlocked.count("timers-1"));
  CHECK(p.unlocked.count("timers-5"));
  CHECK_FALSE(p.unlocked.count("timers-15"));
  CHECK(unlocked.count() == 2);
  recordTaskCompleted(*db);
  CHECK(recordTaskUncompleted(*db).tasksCompleted == 0);
  CHECK(recordTaskUncompleted(*db).tasksCompleted == 0);  // floors at 0
  CHECK(getAchievementProgress(*db).unlocked.count("tasks-1"));
  CHECK(recordCellsCreated(*db, -3).noteCellsCreated == 0);
  CHECK(recordCellsCreated(*db, 10).unlocked.count("cells-10"));
  CHECK(recordNoteCreated(*db).notesCreated == 1);
  AchievementProgress restored;
  restored.gamingMs = 7;
  restored.unlocked["games-1h"] = 3;
  CHECK(restoreAchievementProgress(*db, restored));
  auto r = getAchievementProgress(*db);
  CHECK(r.gamingMs == 7);
  CHECK(r.timersCreated == 0);
  CHECK(r.unlocked.size() == 1);
}
