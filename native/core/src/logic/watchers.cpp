#include "shiba/core/logic/watchers.hpp"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

#include "shiba/core/logic/calendar_recurrence.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {

namespace {

WatcherAction notify(std::string title, std::string body) {
  WatcherAction a;
  a.kind = WatcherAction::Kind::Notify;
  a.title = std::move(title);
  a.body = std::move(body);
  return a;
}

WatcherAction simple(WatcherAction::Kind kind, std::string id) {
  WatcherAction a;
  a.kind = kind;
  a.id = std::move(id);
  return a;
}

}  // namespace

// ---- clock ----------------------------------------------------------------------

std::vector<Alarm> findDueAlarms(const std::vector<Alarm>& alarms, TimeMs now) {
  const LocalTime lt = toLocal(now);
  std::vector<Alarm> due;
  for (const Alarm& alarm : alarms) {
    if (!alarm.enabled) continue;
    if (alarm.hour != lt.hour || alarm.minute != lt.minute) continue;
    const bool dayMatches = alarm.daysOfWeek.empty() || std::find(alarm.daysOfWeek.begin(), alarm.daysOfWeek.end(),
                                                                  lt.weekday) != alarm.daysOfWeek.end();
    if (!dayMatches) continue;
    if (alarm.lastTriggeredAt && now - *alarm.lastTriggeredAt < kAlarmRefireGuardMs) continue;
    due.push_back(alarm);
  }
  return due;
}

void applyAlarmTriggered(Alarm& alarm, TimeMs now) {
  alarm.lastTriggeredAt = now;
  if (alarm.repeat == AlarmRepeat::Once) alarm.enabled = false;
}

std::vector<CountdownTimer> findExpiredCountdownTimers(const std::vector<CountdownTimer>& timers, TimeMs now) {
  std::vector<CountdownTimer> out;
  for (const CountdownTimer& t : timers) {
    if (t.status == CountdownTimerStatus::Running && t.endsAt && *t.endsAt <= now) out.push_back(t);
  }
  return out;
}

void applyCountdownFinished(CountdownTimer& timer, TimeMs now) {
  timer.status = CountdownTimerStatus::Finished;
  timer.remainingMs = 0;
  timer.endsAt = std::nullopt;
  timer.updatedAt = now;
}

std::vector<WatcherAction> checkClock(const std::vector<Alarm>& alarms, const std::vector<CountdownTimer>& timers,
                                      TimeMs now) {
  std::vector<WatcherAction> actions;
  for (const Alarm& alarm : findDueAlarms(alarms, now)) {
    actions.push_back(simple(WatcherAction::Kind::MarkAlarmTriggered, alarm.id));
    actions.push_back(notify("\xE2\x8F\xB0 " + alarm.name, "Alarm"));  // alarm clock emoji
    actions.push_back(simple(WatcherAction::Kind::RingAlert, ""));
  }
  // The TS finalizes every expired timer in one store write, then notifies.
  const std::vector<CountdownTimer> expired = findExpiredCountdownTimers(timers, now);
  for (const CountdownTimer& timer : expired) {
    actions.push_back(simple(WatcherAction::Kind::FinishCountdownTimer, timer.id));
  }
  for (const CountdownTimer& timer : expired) {
    actions.push_back(notify("\xE2\x8F\xB1\xEF\xB8\x8F " + timer.name, "Time's up"));  // stopwatch emoji
    actions.push_back(simple(WatcherAction::Kind::RingAlert, ""));
  }
  return actions;
}

// ---- deadlines, recurring tasks, timer-linked tasks -------------------------------

std::vector<WatcherAction> checkDeadlines(const std::vector<Task>& tasks, TimeMs now) {
  std::vector<WatcherAction> actions;
  for (const Task& task : tasks) {
    if (task.status == TaskStatus::Finished || !task.deadline || task.deadlineNotifiedAt) continue;
    const bool isOverdue = *task.deadline < now;
    const bool isNear = *task.deadline - now <= kNearDeadlineWindowMs;
    if (!isOverdue && !isNear) continue;
    actions.push_back(notify(isOverdue ? "Task overdue" : "Task due soon", task.name));
    actions.push_back(simple(WatcherAction::Kind::MarkTaskDeadlineNotified, task.id));
  }
  return actions;
}

// Recurring tasks are marked complete like any other, but a completion schedules
// a reset (task.nextDueAt). This flips those tasks back to 'todo' once their
// reset time arrives, firing both an in-app toast and an OS notification —
// mirroring how achievement unlocks are surfaced.
std::vector<WatcherAction> checkRecurring(const std::vector<Task>& tasks, TimeMs now) {
  std::vector<WatcherAction> actions;
  for (const Task& task : tasks) {
    if (!task.recurrence || task.status != TaskStatus::Finished || !task.nextDueAt) continue;
    if (now < *task.nextDueAt) continue;
    actions.push_back(simple(WatcherAction::Kind::ResetRecurringTask, task.id));
    WatcherAction b = simple(WatcherAction::Kind::BroadcastRecurringDue, task.id);
    b.title = task.name;
    actions.push_back(std::move(b));
    actions.push_back(notify("Recurring task due", "Time to do \"" + task.name + "\" again"));
  }
  return actions;
}

std::vector<WatcherAction> checkRunningTimers(const std::vector<Timer>& timers, TimeMs now) {
  std::vector<WatcherAction> actions;
  for (const Timer& timer : timers) {
    if (!timer.runningSince) continue;
    WatcherAction a = simple(WatcherAction::Kind::CheckTimerLinkedTasks, timer.id);
    a.value = timer.accumulatedMs + std::max<int64_t>(0, now - *timer.runningSince);
    actions.push_back(std::move(a));
  }
  return actions;
}

std::vector<Id> timerLinkedTasksReached(const std::vector<Task>& tasks, const Id& timerId, int64_t elapsedMs) {
  std::vector<Id> out;
  for (const Task& task : tasks) {
    if (task.linkedTimerId && *task.linkedTimerId == timerId && task.timerTargetMs &&
        task.status != TaskStatus::Finished && elapsedMs >= *task.timerTargetMs) {
      out.push_back(task.id);
    }
  }
  return out;
}

// ---- calendar reminders -------------------------------------------------------------

std::string calendarReminderKey(TimeMs occurrenceStartMs, int minutes) {
  return std::to_string(occurrenceStartMs) + ":" + std::to_string(minutes);
}

std::string describeLead(int minutes) {
  if (minutes <= 0) return "Starting now";
  if (minutes < 60) return "In " + std::to_string(minutes) + " min";
  if (minutes % 60 == 0) return "In " + std::to_string(minutes / 60) + "h";
  return "In " + std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
}

std::string formatTimeEnUs(TimeMs ms) {
  const LocalTime lt = toLocal(ms);
  const int hour12 = lt.hour % 12 == 0 ? 12 : lt.hour % 12;
  char buf[16];
  std::snprintf(buf, sizeof buf, "%d:%02d %s", hour12, lt.minute, lt.hour < 12 ? "AM" : "PM");
  return buf;
}

std::string formatEventTime(TimeMs startMs, bool allDay, const std::function<std::string(TimeMs)>& formatTime) {
  if (allDay) return "All day";
  return formatTime ? formatTime(startMs) : formatTimeEnUs(startMs);
}

std::vector<WatcherAction> checkReminders(const std::vector<CalendarEvent>& events,
                                          const std::vector<CalendarCollection>& calendars, TimeMs now,
                                          const std::function<std::string(TimeMs)>& formatTime) {
  std::unordered_map<Id, const CalendarCollection*> byId;
  for (const CalendarCollection& c : calendars) byId[c.id] = &c;

  std::vector<WatcherAction> actions;
  for (const CalendarEvent& event : events) {
    if (event.reminderMinutes.empty()) continue;
    // A hidden calendar shouldn't be sending notifications — unchecking it in the
    // sidebar is the natural way to mute a noisy shared calendar.
    const auto cal = byId.find(event.calendarId);
    if (cal != byId.end() && !cal->second->visible) continue;

    for (int minutes : event.reminderMinutes) {
      const int64_t leadMs = static_cast<int64_t>(minutes) * 60000;
      // The occurrence this reminder could be for: the first one whose trigger
      // point hasn't yet fallen outside the grace window.
      const auto occurrence = nextOccurrenceAfter(event, now - kMissedReminderGraceMs + leadMs);
      if (!occurrence) continue;

      const TimeMs triggerAt = occurrence->startMs - leadMs;
      if (triggerAt > now) continue;
      if (now - triggerAt > kMissedReminderGraceMs) continue;
      // Checked against the snapshot passed in, as the TS checks the event it
      // listed: a reminder minute listed twice fires twice in one check.
      const std::string key = calendarReminderKey(occurrence->startMs, minutes);
      if (std::find(event.firedReminders.begin(), event.firedReminders.end(), key) != event.firedReminders.end()) {
        continue;
      }

      WatcherAction mark = simple(WatcherAction::Kind::MarkReminderFired, event.id);
      mark.value = occurrence->startMs;
      mark.minutes = minutes;
      actions.push_back(std::move(mark));

      const std::string when = formatEventTime(occurrence->startMs, event.allDay, formatTime);
      const std::string sep = " \xC2\xB7 ";  // middle dot
      const std::string detail = !event.location.empty()
                                     ? describeLead(minutes) + sep + when + sep + event.location
                                     : describeLead(minutes) + sep + when;

      // Two channels on purpose. The OS notification reaches the user when the
      // window is closed or in the background — which, for an app that hides to
      // the tray, is most of the time. The in-app toast covers the case the OS
      // one can't: the user is looking right at the app.
      actions.push_back(notify("\xF0\x9F\x93\x85 " + event.title, detail));  // calendar emoji
      WatcherAction b;
      b.kind = WatcherAction::Kind::BroadcastCalendarReminder;
      b.id = event.id;
      b.reminder = CalendarReminder{event.id, event.title, detail, occurrence->startMs, minutes};
      actions.push_back(std::move(b));
    }
  }
  return actions;
}

}  // namespace shiba::core
