// Golden tests for calendarGrid.ts: day arithmetic (DST, month ends, leap
// years), view windows, item builders, per-day bucketing and the overlap layout.
#include "golden_util.hpp"

#include "shiba/core/logic/calendar_grid.hpp"

using namespace shiba;
using namespace shiba::core;
using namespace shiba::core::calgrid;
using golden::json;
using golden::parseList;
using golden::same;

namespace {

CalendarViewMode viewOf(const std::string& s) {
  if (s == "month") return CalendarViewMode::Month;
  if (s == "week") return CalendarViewMode::Week;
  if (s == "day") return CalendarViewMode::Day;
  return CalendarViewMode::Agenda;
}

const char* sourceName(CalendarItemSource s) {
  switch (s) {
    case CalendarItemSource::Local: return "local";
    case CalendarItemSource::Google: return "google";
    case CalendarItemSource::Alarm: return "alarm";
    case CalendarItemSource::Task: return "task";
  }
  return "?";
}

json optJson(const Opt<std::string>& s) { return s ? json(*s) : json(nullptr); }

json itemJson(const CalendarItem& i) {
  json j = {{"key", i.key},           {"source", sourceName(i.source)}, {"title", i.title},
            {"startMs", i.startMs},   {"endMs", i.endMs},               {"allDay", i.allDay},
            {"colorHex", i.colorHex}, {"location", i.location},         {"eventId", optJson(i.eventId)},
            {"calendarId", optJson(i.calendarId)}, {"readOnly", i.readOnly}, {"pendingSync", i.pendingSync},
            {"recurring", i.recurring}, {"alarmId", optJson(i.alarmId)}, {"taskId", optJson(i.taskId)},
            {"done", i.done}};
  if (i.dragging) j["dragging"] = true;
  return j;
}

json itemsJson(const std::vector<CalendarItem>& items) {
  json out = json::array();
  for (const auto& i : items) out.push_back(itemJson(i));
  return out;
}

json windowJson(const TimeWindow& w) { return {{"startMs", w.startMs}, {"endMs", w.endMs}}; }

void runZone(const golden::Zone& zone) {
  const json f = golden::loadFixture(zone.dir, "grid");
  const std::string z = std::string(" [") + zone.tz + "]";
  const int64_t now = f["now"];

  for (const auto& a : f["arithmetic"]) {
    const int64_t anchor = a["anchor"];
    const std::string label = std::to_string(anchor) + z;
    same("grid.startOfDay", a["startOfDay"], startOfDay(anchor), label);
    for (const auto& p : a["addDays"]) same("grid.addDays", p[1], addDays(anchor, p[0].get<int>()), label + " " + p.dump());
    for (const auto& p : a["addMonths"]) same("grid.addMonths", p[1], addMonths(anchor, p[0].get<int>()), label + " " + p.dump());
    same("grid.startOfWeek", a["startOfWeek"], startOfWeek(anchor), label);
    same("grid.startOfMonth", a["startOfMonth"], startOfMonth(anchor), label);
    for (const auto& p : a["atHour"]) same("grid.atHour", p[1], atHour(startOfDay(anchor), p[0].get<int>()), label + " " + p.dump());
    same("grid.monthGridStart", a["monthGridStart"], monthGridStart(anchor), label);
    same("grid.isToday", a["isToday"], isToday(anchor, now), label);
    for (const auto& p : a["windows"]) same("grid.viewWindow", p[1], windowJson(viewWindow(viewOf(p[0]), anchor)), label + " " + p.dump());
    for (const auto& p : a["steps"]) {
      same("grid.stepAnchor", p[2], stepAnchor(viewOf(p[0]), anchor, p[1].get<int>()), label + " " + p.dump());
    }
    for (const auto& p : a["snap"]) {
      same("grid.snapToSlot", p[1], snapToSlot(anchor + 7 * 60000 + 30000, p[0].get<int>()), label + " " + p.dump());
    }
  }

  const auto calendars = parseList<CalendarCollection>(f["calendars"]);
  const auto events = parseList<CalendarEvent>(f["events"]);
  const auto alarms = parseList<Alarm>(f["alarms"]);
  const auto tasks = parseList<Task>(f["tasks"]);
  for (const auto& b : f["builds"]) {
    const int64_t ws = b["window"]["startMs"];
    const int64_t we = b["window"]["endMs"];
    const std::string label = b["window"].dump() + z;
    same("grid.buildEventItems", b["events"], itemsJson(buildEventItems(events, calendars, ws, we)), label);
    same("grid.buildAlarmItems", b["alarms"], itemsJson(buildAlarmItems(alarms, ws, we, now)), label);
    same("grid.buildTaskItems", b["tasks"], itemsJson(buildTaskItems(tasks, ws, we)), label);
  }

  // Rebuild the week's items exactly as the harness did and lay out each day.
  const json& weekWindow = f["builds"][1]["window"];
  std::vector<CalendarItem> all = buildEventItems(events, calendars, weekWindow["startMs"], weekWindow["endMs"]);
  for (auto& i : buildAlarmItems(alarms, weekWindow["startMs"], weekWindow["endMs"], now)) all.push_back(i);
  for (auto& i : buildTaskItems(tasks, weekWindow["startMs"], weekWindow["endMs"])) all.push_back(i);
  same("grid.allItems", f["allItems"], itemsJson(all), "week" + z);
  for (const auto& d : f["days"]) {
    const int64_t dayStart = d["dayStart"];
    const std::string label = std::to_string(dayStart) + z;
    json onDay = json::array();
    for (const auto& i : itemsOnDay(all, dayStart)) onDay.push_back(i.key);
    same("grid.itemsOnDay", d["onDay"], onDay, label);
    json allDay = json::array();
    for (const auto& i : allDayItems(all, dayStart)) allDay.push_back(i.key);
    same("grid.allDayItems", d["allDay"], allDay, label);
    json layout = json::array();
    for (const auto& p : layoutDayItems(itemsOnDay(all, dayStart), dayStart)) {
      layout.push_back({{"key", p.item.key}, {"topPct", p.topPct}, {"heightPct", p.heightPct}, {"column", p.column}, {"columns", p.columns}});
    }
    same("grid.layoutDayItems", d["layout"], layout, label);
  }
}

}  // namespace

TEST_CASE("golden: calendar grid") {
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    runZone(zone);
  }
}
