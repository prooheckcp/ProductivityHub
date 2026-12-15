// Golden tests for calendarRecurrence.ts: expansion, next occurrence, RRULE
// generation and the human summary, per time zone (DST cases in New York).
#include "golden_util.hpp"

#include <unordered_map>

#include "shiba/core/logic/calendar_recurrence.hpp"

using namespace shiba;
using namespace shiba::core;
using golden::json;
using golden::same;

namespace {

Opt<CalendarRecurrence> readRecurrence(const json& j) {
  if (j.is_null()) return std::nullopt;
  return golden::parse<CalendarRecurrence>(j);
}

json occurrenceJson(const CalendarOccurrence& o) {
  return {{"key", o.key}, {"eventId", o.eventId}, {"startMs", o.startMs}, {"endMs", o.endMs}};
}

}  // namespace

TEST_CASE("golden: calendar recurrence") {
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    const json f = golden::loadFixture(zone.dir, "recurrence");
    const std::string z = std::string(" [") + zone.tz + "]";

    std::unordered_map<std::string, RecurringEventRef> events;
    for (const auto& e : f["events"]) {
      events[e["id"]] = RecurringEventRef{e["id"], e["startMs"], e["endMs"], readRecurrence(e["recurrence"])};
    }
    for (const auto& c : f["expand"]) {
      json out = json::array();
      for (const auto& o : expandOccurrences(events.at(c["event"]), c["ws"], c["we"])) out.push_back(occurrenceJson(o));
      same("recurrence.expand", c["out"], out, c["event"].get<std::string>() + " " + c["ws"].dump() + z);
    }
    for (const auto& c : f["next"]) {
      const auto o = nextOccurrenceAfter(events.at(c["event"]), c["from"].get<int64_t>());
      same("recurrence.next", c["out"], o ? occurrenceJson(*o) : json(nullptr),
           c["event"].get<std::string>() + " from " + c["from"].dump() + z);
    }
    for (const auto& c : f["rrule"]) {
      same("recurrence.rrule", c["out"], toRRuleLines(readRecurrence(c["recurrence"])), c["recurrence"].dump() + z);
    }
    for (const auto& c : f["describe"]) {
      same("recurrence.describe", c["out"], describeCalendarRecurrence(readRecurrence(c["recurrence"])),
           c["recurrence"].dump() + z);
    }
  }
}
