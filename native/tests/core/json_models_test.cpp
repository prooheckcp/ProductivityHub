// JSON conversion of every model, enum strings, and the TypeScript load-time
// normalisation (legacy shapes, defaults).
#include <doctest/doctest.h>

#include "shiba/core/enums.hpp"
#include "shiba/core/json_models.hpp"

using namespace shiba;
using nlohmann::json;
using nlohmann::ordered_json;

namespace {

// to JSON -> text -> parse -> model -> JSON must be identical, for both json types.
template <class T>
void roundTrip(const T& v) {
  ordered_json j = v;
  const std::string text = j.dump();
  T back = json::parse(text).get<T>();
  ordered_json j2 = back;
  CHECK(text == j2.dump());
  json unordered = v;
  T back2 = unordered.get<T>();
  ordered_json j3 = back2;
  CHECK(text == j3.dump());
}

}  // namespace

TEST_CASE("enums: toString/fromString use the TypeScript literals") {
  CHECK(std::string(toString(TaskStatus::InProgress)) == "in_progress");
  CHECK(std::string(toString(TaskStatus::UnderReview)) == "under_review");
  CHECK(std::string(toString(StatsRangeKey::Day1)) == "1d");
  CHECK(std::string(toString(StatsRangeKey::Day30)) == "30d");
  CHECK(std::string(toString(AchievementCategory::TimerUsage)) == "timerUsage");
  CHECK(std::string(toString(AchievementCategory::NoteCells)) == "noteCells");
  CHECK(std::string(toString(GoogleCalendarStatus::Disconnected)) == "disconnected");
  CHECK(std::string(toString(NoteBlockType::Drawing)) == "drawing");
  CHECK(std::string(toString(LeaderboardPeriod::Weekly)) == "weekly");
  CHECK((fromString<TaskStatus>("finished") == TaskStatus::Finished));
  CHECK((fromString<FontChoice>("comic") == FontChoice::Comic));
  CHECK((fromString<CalendarRecurrenceFreq>("yearly") == CalendarRecurrenceFreq::Yearly));
  CHECK_FALSE(fromString<TaskStatus>("Finished").has_value());
  CHECK_FALSE(fromString<AuthMode>("").has_value());
  // Every value survives a round trip.
  for (auto v : {WakaTimeImportStatus::Idle, WakaTimeImportStatus::Pending, WakaTimeImportStatus::Done,
                 WakaTimeImportStatus::Error})
    CHECK(fromString<WakaTimeImportStatus>(toString(v)) == v);
  for (auto v : {AppDetailRange::Today, AppDetailRange::Week, AppDetailRange::Month, AppDetailRange::Year,
                 AppDetailRange::All})
    CHECK(fromString<AppDetailRange>(toString(v)) == v);
  for (auto v : {CountdownTimerStatus::Idle, CountdownTimerStatus::Running, CountdownTimerStatus::Paused,
                 CountdownTimerStatus::Finished})
    CHECK(fromString<CountdownTimerStatus>(toString(v)) == v);
  for (auto v : {NoteFileKind::Image, NoteFileKind::Pdf, NoteFileKind::Audio, NoteFileKind::Other})
    CHECK(fromString<NoteFileKind>(toString(v)) == v);
}

TEST_CASE("json: Timer keeps TS key order, nulls and integers") {
  Timer t;
  t.id = "t1";
  t.name = "Focus";
  t.description = "";
  t.createdAt = 1;
  t.updatedAt = 2;
  t.accumulatedMs = 3;
  t.runningSince = 4;
  ordered_json j = t;
  CHECK(j.dump() ==
        R"({"id":"t1","name":"Focus","description":"","imagePath":null,"createdAt":1,"updatedAt":2,"accumulatedMs":3,"runningSince":4,"lastResetAt":null})");
  roundTrip(t);
}

TEST_CASE("json: optional (?:) fields are omitted, nullable ones written as null") {
  CodeStatsEntry e{"k", "Label", 5, std::nullopt};
  CHECK(ordered_json(e).dump() == R"({"key":"k","label":"Label","ms":5})");
  e.language = "C++";
  CHECK(ordered_json(e).dump() == R"({"key":"k","label":"Label","ms":5,"language":"C++"})");
  StatsQuery q;
  q.range = StatsRangeKey::Custom;
  CHECK(ordered_json(q).dump() == R"({"range":"custom"})");
  q.startMs = 10;
  q.category = "Games";
  CHECK(ordered_json(q).dump() == R"({"range":"custom","startMs":10,"category":"Games"})");
  StatsEntry s{"a", "A", 1, std::nullopt, std::nullopt};
  CHECK(ordered_json(s).dump() == R"({"key":"a","label":"A","ms":1})");
  AppUsageSession a;
  CHECK(ordered_json(a).dump().find(R"("appPath":null)") != std::string::npos);
}

TEST_CASE("json: integral doubles print like JavaScript numbers") {
  DrawingStroke s{"#000", 2.0, {0, 1.5, 3}};
  CHECK(ordered_json(s).dump() == R"({"color":"#000","size":2,"points":[0,1.5,3]})");
  CHECK(core::jsNumber(0.125).dump() == "0.125");
  CHECK(core::jsNumber(42).dump() == "42");
}

TEST_CASE("json: tagged unions write only the active variant") {
  NoteBlock md;
  md.id = "b";
  md.type = NoteBlockType::Markdown;
  md.text = "hi";
  CHECK(ordered_json(md).dump() == R"({"id":"b","type":"markdown","text":"hi"})");
  NoteBlock pdf;
  pdf.id = "p";
  pdf.type = NoteBlockType::Pdf;
  pdf.name = "x.pdf";
  pdf.path = "a/x.pdf";
  CHECK(ordered_json(pdf).dump() == R"({"id":"p","type":"pdf","name":"x.pdf","path":"a/x.pdf"})");
  NoteBlock drawing;
  drawing.id = "d";
  drawing.type = NoteBlockType::Drawing;
  CHECK(ordered_json(drawing).dump() == R"({"id":"d","type":"drawing","strokes":[],"height":240})");

  WakaTimeImportState idle;
  CHECK(ordered_json(idle).dump() == R"({"status":"idle"})");
  WakaTimeImportState pending;
  pending.status = WakaTimeImportStatus::Pending;
  pending.startedAt = 5;
  pending.percent = 12.5;
  CHECK(ordered_json(pending).dump() == R"({"status":"pending","dumpId":null,"startedAt":5,"percent":12.5})");
  WakaTimeImportState done;
  done.status = WakaTimeImportStatus::Done;
  done.summary = WakaTimeImportSummary{3, 100, 5, "2026-01-01", 77, {{"C++", 60}}};
  roundTrip(done);
  WakaTimeImportState error;
  error.status = WakaTimeImportStatus::Error;
  error.message = "boom";
  CHECK(ordered_json(error).dump() == R"({"status":"error","message":"boom"})");
}

TEST_CASE("json: reading is tolerant (missing fields default, wrong types ignored, unknown keys dropped)") {
  auto t = json::parse(R"({"id":"x","name":5,"accumulatedMs":12.6,"runningSince":"nope","extra":true})").get<Timer>();
  CHECK(t.id == "x");
  CHECK(t.name.empty());
  CHECK(t.accumulatedMs == 13);
  CHECK_FALSE(t.runningSince.has_value());
  CHECK_FALSE(t.imagePath.has_value());

  // store/settings.ts: { ...DEFAULT_SETTINGS, ...file }
  auto s = json::parse(R"({"backgroundGradient":"ocean","buttonGradient":"legacy"})").get<AppSettings>();
  CHECK(s.backgroundGradient == "ocean");
  CHECK((s.font == FontChoice::System));
  CHECK(s.showTimerOverlay);
  CHECK_FALSE(s.language.has_value());

  // store/calendar.ts normalizeEvent defaults
  auto e = json::parse(R"({"id":"e","calendarId":"c","title":"T","startMs":1,"endMs":2})").get<CalendarEvent>();
  CHECK(e.description.empty());
  CHECK(e.reminderMinutes.empty());
  CHECK_FALSE(e.pendingSync);
  CHECK_FALSE(e.recurrence.has_value());
  CHECK((e.source == CalendarSource::Local));

  // store/achievements.ts DEFAULT_PROGRESS merge
  auto p = json::parse(R"({"timersCreated":3,"unlocked":{"timers-1":10}})").get<AchievementProgress>();
  CHECK(p.timersCreated == 3);
  CHECK(p.gamingMs == 0);
  CHECK(p.unlocked.at("timers-1") == 10);

  // Older app-usage rows have no appPath at all.
  auto a = json::parse(R"({"id":"a","appName":"Finder","startedAt":1,"endedAt":2,"durationMs":1})").get<AppUsageSession>();
  CHECK_FALSE(a.appPath.has_value());
}

TEST_CASE("json: legacy tasks (store/todo.ts normalizeTask)") {
  auto done = json::parse(R"({"id":"t","categoryId":"c","completed":true,"completedAt":1234})").get<Task>();
  CHECK((done.status == TaskStatus::Finished));
  CHECK(done.statusChangedAt == 1234);
  CHECK(done.completionCount == 0);
  CHECK_FALSE(done.recurrence.has_value());
  auto open = json::parse(R"({"id":"t","categoryId":"c","completed":false,"completedAt":null})").get<Task>();
  CHECK((open.status == TaskStatus::Todo));
  CHECK_FALSE(open.statusChangedAt.has_value());
  // An explicit status wins over the legacy flag.
  auto both = json::parse(R"({"status":"under_review","completed":true,"statusChangedAt":5,"completedAt":9})").get<Task>();
  CHECK((both.status == TaskStatus::UnderReview));
  CHECK(both.statusChangedAt == 5);
}

TEST_CASE("json: legacy notes become blocks (store/notes.ts normalizeNote)") {
  auto arr = json::parse(R"([
    {"id":"n1","title":"Old","content":"First para\nstill first\n\n  \n\nSecond  \n\n\n","images":["i.png"],
     "pdfs":[{"id":"p","name":"doc.pdf","path":"a/doc.pdf"}],"createdAt":1,"updatedAt":2},
    {"id":"n2","title":"New","order":7,"blocks":[{"id":"b","type":"markdown","text":"x"}]}
  ])");
  auto notes = core::notesFromJson(arr);
  REQUIRE(notes.size() == 2);
  const auto& n1 = notes[0];
  REQUIRE(n1.blocks.size() == 4);
  CHECK(n1.blocks[0].text == "First para\nstill first");
  CHECK(n1.blocks[1].text == "Second");
  CHECK((n1.blocks[2].type == NoteBlockType::Image));
  CHECK(n1.blocks[2].path == "i.png");
  CHECK((n1.blocks[3].type == NoteBlockType::Pdf));
  CHECK(n1.blocks[3].name == "doc.pdf");
  CHECK_FALSE(n1.blocks[0].id.empty());
  CHECK(n1.order == 0);  // missing order -> array index
  CHECK_FALSE(n1.groupId.has_value());
  CHECK(notes[1].order == 7);
  CHECK(notes[1].blocks.size() == 1);
}

TEST_CASE("json: dumpLikeJs matches JSON.stringify(value, null, 2)") {
  ordered_json j;
  j["a"] = 1;
  j["b"] = ordered_json::array();
  j["c"] = ordered_json::object();
  j["d"] = {1, 2};
  j["e"] = "日本 \"q\" \n\x01";
  j["f"] = nullptr;
  CHECK(core::dumpLikeJs(j) ==
        "{\n  \"a\": 1,\n  \"b\": [],\n  \"c\": {},\n  \"d\": [\n    1,\n    2\n  ],\n  \"e\": \"日本 \\\"q\\\" \\n\\u0001\",\n  \"f\": null\n}");
}

TEST_CASE("json: every model round-trips") {
  Timer timer{"t", "n", "d", "img", 1, 2, 3, 4, 5};
  roundTrip(timer);
  roundTrip(TimerSession{"s", "t", "n", 1, 2, 1});
  roundTrip(TimerFormInput{"n", "d", std::nullopt});
  roundTrip(AppUsageSession{"a", "App", "/p", 1, 2, 1});
  roundTrip(CodingSession{"c", "/f.ts", "f.ts", "proj", "TypeScript", 1, 2, 1});
  roundTrip(CodeStatsEntry{"k", "l", 1, "C"});
  CodeStatsResult csr;
  csr.totalMs = 5;
  csr.byLanguage = {{"ts", "TypeScript", 5, std::nullopt}};
  csr.byProject = {{"p", "P", 5, std::nullopt}};
  csr.byProjectFile["p"] = {{"f", "f.ts", 5, "TypeScript"}};
  csr.importedMs = 2;
  roundTrip(csr);
  roundTrip(ImportedCodingDay{"2026-01-01", "Go", 9});
  roundTrip(LanguageMs{"Go", 9});
  roundTrip(WakaTimeImportSummary{1, 2, 3, "2026-01-01", 4, {{"Go", 1}}});
  CodeTrackerStatus cts;
  cts.port = 51820;
  cts.current = CodeTrackerCurrent{"a.ts", "TypeScript", 9};
  cts.lastHeartbeatAt = 10;
  roundTrip(cts);
  roundTrip(StatsEntry{"k", "l", 1, "/app", "Games"});
  roundTrip(StatsQuery{StatsRangeKey::All, 1, 2, "Games"});
  StatsResult sr;
  sr.range = StatsRangeKey::Day30;
  sr.timers = {{"t", "T", 1, std::nullopt, std::nullopt}};
  sr.categorySupport = true;
  sr.availableCategories = {"Games"};
  roundTrip(sr);
  roundTrip(AppDetailQuery{"Safari", AppDetailRange::Year});
  roundTrip(TodoStatsEntry{"p", "P", 3});
  roundTrip(TodoStatsResult{3, {{"p", "P", 3}}});
  roundTrip(AppDetailBucket{"k", "l", 4});
  TimeDetail td;
  td.totalMs = 1;
  td.averageUnit = "day";
  td.breakdown = {{"k", "l", 1}};
  roundTrip(td);
  AppDetailResult adr;
  adr.appName = "Safari";
  adr.appPath = "/A";
  adr.range = AppDetailRange::Month;
  adr.windowMs = 7;
  roundTrip(adr);
  TimerDetailResult tdr;
  tdr.timerId = "t";
  tdr.deleted = true;
  roundTrip(tdr);
  LanguageDetailResult ldr;
  ldr.language = "Go";
  ldr.byProject = {{"p", "P", 1, std::nullopt}};
  ldr.importedMs = 3;
  roundTrip(ldr);
  AppSettings settings;
  settings.textColor = "#fff";
  settings.language = "pt";
  roundTrip(settings);
  roundTrip(Project{"p", "P", "d", std::nullopt, 7, 100, 1, 2});
  roundTrip(ProjectFormInput{"P", "d", "i", std::nullopt, 5});
  roundTrip(Category{"c", "p", "C", 2, 1, 2});
  roundTrip(CategoryFormInput{"C"});
  Recurrence rec{RecurrenceMode::Custom, RecurrenceCalendarMode::Month, {}, {1, 15}};
  roundTrip(rec);
  Task task;
  task.id = "k";
  task.categoryId = "c";
  task.parentTaskId = "k0";
  task.images = {"a.png"};
  task.priority = TaskPriority::Urgent;
  task.status = TaskStatus::UnderReview;
  task.recurrence = rec;
  task.deadline = 5;
  roundTrip(task);
  TaskFormInput tfi;
  tfi.name = "x";
  tfi.recurrence = rec;
  roundTrip(tfi);
  roundTrip(Alarm{"a", "Wake", 7, 30, AlarmRepeat::Weekly, {1, 2}, false, 5, 1, 2});
  roundTrip(AlarmFormInput{"Wake", 7, 30, AlarmRepeat::Once, {}, true});
  roundTrip(CountdownTimer{"c", "Tea", 1000, 500, CountdownTimerStatus::Running, 99, 1, 2});
  roundTrip(CountdownTimerFormInput{"Tea", 1000});
  CalendarRecurrence crec{CalendarRecurrenceFreq::Monthly, 2, {1}, 5, 999};
  roundTrip(crec);
  roundTrip(CalendarCollection{"c", "g@x", "Cal", "rose", false, true, true, CalendarSource::Google, 3, 1, 2});
  CalendarEvent ev;
  ev.id = "e";
  ev.calendarId = "c";
  ev.source = CalendarSource::Google;
  ev.googleEventId = "ge";
  ev.recurrence = crec;
  ev.reminderMinutes = {5};
  ev.taskIds = {"k"};
  ev.firedReminders = {"1:5"};
  ev.pendingSync = true;
  roundTrip(ev);
  CalendarEventFormInput cfi;
  cfi.calendarId = "c";
  cfi.recurrence = crec;
  roundTrip(cfi);
  roundTrip(CalendarReminder{"e", "T", "In 5 min", 1, 5});
  GoogleCalendarState gcs;
  gcs.status = GoogleCalendarStatus::Connected;
  gcs.account = "a@b";
  gcs.configured = true;
  roundTrip(gcs);
  roundTrip(AchievementDef{"timers-1", AchievementCategory::Timers, 1, "First", "Desc"});
  AchievementProgress ap;
  ap.codingMs = 5;
  ap.unlocked = {{"a", 1}, {"b", 2}};
  roundTrip(ap);
  AchievementSummary as;
  as.id = "x";
  as.progress = 0.25;
  as.unlockedAt = 4;
  roundTrip(as);
  roundTrip(RecentProjectLink{"p", "P", "T", 3});
  roundTrip(RecentNoteLink{"n", "N", 3});
  HomeSummary hs;
  hs.timerMsToday = 5;
  hs.recentTimers = {timer};
  hs.recentProject = RecentProjectLink{"p", "P", "T", 3};
  hs.recentAchievements = {as};
  roundTrip(hs);
  roundTrip(DrawingStroke{"#fff", 3.5, {1, 2.25}});
  NoteBlock table;
  table.id = "t";
  table.type = NoteBlockType::Table;
  table.rows = {{"h"}, {"v"}};
  roundTrip(table);
  roundTrip(NoteGroup{"g", "G", "blue", 1, 1, 2});
  Note note;
  note.id = "n";
  note.groupId = "g";
  note.blocks = {table};
  roundTrip(note);
  roundTrip(NoteFormInput{"T", std::nullopt, "g", {table}});
  roundTrip(NoteGroupFormInput{"G", "red"});
  roundTrip(NoteFile{"f", "F", "p", NoteFileKind::Audio, std::nullopt, "n", 1, 1, 2});
  roundTrip(NoteFileFormInput{"F", "p", NoteFileKind::Pdf, "g", std::nullopt});
  roundTrip(AuthState{AuthMode::Account, "u", true, "u"});
  roundTrip(Profile{"u", "name", std::nullopt, "JP", "2026-01-01T00:00:00.000Z"});
  roundTrip(LeaderboardEntry{"u", "n", std::nullopt, "PT", 100, 1});
  DataBundle bundle;
  bundle.exportedAt = 9;
  bundle.timers = {timer};
  bundle.notes = {note};
  bundle.calendarEvents = {ev};
  roundTrip(bundle);
}
