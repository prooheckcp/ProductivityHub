// Golden tests for the watcher decisions: each fixture step is one check run of
// the real TypeScript watcher with the store contents before it, the actions it
// took (notifications, sounds, store updates, broadcasts) and the store after.
#include "golden_util.hpp"

#include <set>

#include "shiba/core/logic/watchers.hpp"

using namespace shiba;
using namespace shiba::core;
using golden::json;
using golden::parseList;
using golden::same;
using golden::toJson;

namespace {

const char* kindName(WatcherAction::Kind k) {
  switch (k) {
    case WatcherAction::Kind::Notify: return "Notify";
    case WatcherAction::Kind::RingAlert: return "RingAlert";
    case WatcherAction::Kind::MarkAlarmTriggered: return "MarkAlarmTriggered";
    case WatcherAction::Kind::FinishCountdownTimer: return "FinishCountdownTimer";
    case WatcherAction::Kind::MarkTaskDeadlineNotified: return "MarkTaskDeadlineNotified";
    case WatcherAction::Kind::ResetRecurringTask: return "ResetRecurringTask";
    case WatcherAction::Kind::BroadcastRecurringDue: return "BroadcastRecurringDue";
    case WatcherAction::Kind::CheckTimerLinkedTasks: return "CheckTimerLinkedTasks";
    case WatcherAction::Kind::MarkReminderFired: return "MarkReminderFired";
    case WatcherAction::Kind::BroadcastCalendarReminder: return "BroadcastCalendarReminder";
  }
  return "?";
}

json actionJson(const WatcherAction& a) {
  json j = {{"kind", kindName(a.kind)}};
  switch (a.kind) {
    case WatcherAction::Kind::Notify:
      j["title"] = a.title;
      j["body"] = a.body;
      break;
    case WatcherAction::Kind::RingAlert: break;
    case WatcherAction::Kind::BroadcastRecurringDue:
      j["id"] = a.id;
      j["title"] = a.title;
      break;
    case WatcherAction::Kind::CheckTimerLinkedTasks:
      j["id"] = a.id;
      j["value"] = a.value;
      break;
    case WatcherAction::Kind::MarkReminderFired:
      j["id"] = a.id;
      j["value"] = a.value;
      j["minutes"] = a.minutes;
      break;
    case WatcherAction::Kind::BroadcastCalendarReminder:
      j["id"] = a.id;
      j["reminder"] = toJson(*a.reminder);
      break;
    default: j["id"] = a.id;
  }
  return j;
}

json actionsJson(const std::vector<WatcherAction>& actions) {
  json out = json::array();
  for (const auto& a : actions) out.push_back(actionJson(a));
  return out;
}

template <class T>
json listJson(const std::vector<T>& v) {
  json out = json::array();
  for (const auto& x : v) out.push_back(toJson(x));
  return out;
}

void runZone(const golden::Zone& zone) {
  const json f = golden::loadFixture(zone.dir, "watchers");
  const std::string z = std::string(" [") + zone.tz + "]";

  for (const auto& step : f["clock"]) {
    const int64_t now = step["now"];
    std::vector<Alarm> alarms = parseList<Alarm>(step["before"]["alarms"]);
    std::vector<CountdownTimer> timers = parseList<CountdownTimer>(step["before"]["countdownTimers"]);
    const auto actions = checkClock(alarms, timers, now);
    same("watchers.clock", step["actions"], actionsJson(actions), std::to_string(now) + z);
    // Applying the actions reproduces the store state after the check.
    for (const auto& a : actions) {
      if (a.kind == WatcherAction::Kind::MarkAlarmTriggered) {
        for (Alarm& al : alarms) {
          if (al.id == a.id) applyAlarmTriggered(al, now);
        }
      }
      if (a.kind == WatcherAction::Kind::FinishCountdownTimer) {
        for (CountdownTimer& t : timers) {
          if (t.id == a.id) applyCountdownFinished(t, now);
        }
      }
    }
    same("watchers.clock.apply", step["after"]["alarms"], listJson(alarms), std::to_string(now) + z);
    same("watchers.clock.apply", step["after"]["countdownTimers"], listJson(timers), std::to_string(now) + z);
  }

  for (const auto& step : f["deadlines"]) {
    const auto tasks = parseList<Task>(step["before"]["tasks"]);
    same("watchers.deadlines", step["actions"], actionsJson(checkDeadlines(tasks, step["now"])), step["now"].dump() + z);
  }
  for (const auto& step : f["recurring"]) {
    const auto tasks = parseList<Task>(step["before"]["tasks"]);
    same("watchers.recurring", step["actions"], actionsJson(checkRecurring(tasks, step["now"])), step["now"].dump() + z);
  }
  for (const auto& step : f["timerTasks"]) {
    const auto timers = parseList<Timer>(step["before"]["timers"]);
    std::vector<Task> tasks = parseList<Task>(step["before"]["tasks"]);
    const auto actions = checkRunningTimers(timers, step["now"]);
    same("watchers.timerTasks", step["actions"], actionsJson(actions), step["now"].dump() + z);
    std::set<std::string> reached;
    for (const auto& a : actions) {
      for (const Id& id : timerLinkedTasksReached(tasks, a.id, a.value)) {
        reached.insert(id);
        for (Task& t : tasks) {
          if (t.id == id) t.status = TaskStatus::Finished;
        }
      }
    }
    std::set<std::string> finishedNow;
    const auto before = parseList<Task>(step["before"]["tasks"]);
    const auto after = parseList<Task>(step["after"]["tasks"]);
    for (size_t i = 0; i < after.size(); ++i) {
      if (after[i].status == TaskStatus::Finished && before[i].status != TaskStatus::Finished) finishedNow.insert(after[i].id);
    }
    same("watchers.timerTasks.reached", json(finishedNow), json(reached), step["now"].dump() + z);
  }
  for (const auto& step : f["calendar"]) {
    const auto calendars = parseList<CalendarCollection>(step["before"]["calendars"]);
    const auto events = parseList<CalendarEvent>(step["before"]["events"]);
    same("watchers.calendar", step["actions"], actionsJson(checkReminders(events, calendars, step["now"])),
         step["now"].dump() + z);
  }
  for (const auto& c : f["leads"]) same("watchers.describeLead", c["out"], describeLead(c["minutes"]), c.dump() + z);
  for (const auto& c : f["eventTimes"]) {
    same("watchers.formatEventTime", c["out"], formatEventTime(c["t"], c["allDay"]), c.dump() + z);
  }
}

}  // namespace

TEST_CASE("golden: watcher decisions") {
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    runZone(zone);
  }
}
