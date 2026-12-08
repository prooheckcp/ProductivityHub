// Decision logic of the background watchers in src/main/:
//   clockWatcher.ts (+ findDueAlarms / finalizeExpiredCountdownTimers from store/clock.ts),
//   deadlineNotifier.ts, recurringTaskWatcher.ts, timerTaskWatcher.ts, calendarWatcher.ts.
//
// Each check*() takes the current records and `now` and returns the actions the
// TypeScript performed, in the same order. The engine applies them: store
// updates through the stores, Notify through platform notifications, RingAlert
// as the system beep (three beeps 450 ms apart in the TS), Broadcast* as an
// in-app event. No timers, threads or OS calls here; the engine calls each
// check on its own cadence (the k*IntervalMs constants, as in the TS).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

// 1s resolution so a countdown timer notifies within a second of hitting zero,
// and so alarm hour:minute matching doesn't miss the boundary.
inline constexpr int64_t kClockCheckIntervalMs = 1000;
inline constexpr int64_t kDeadlineCheckIntervalMs = 60 * 1000;
inline constexpr int64_t kNearDeadlineWindowMs = 24LL * 60 * 60 * 1000;
inline constexpr int64_t kRecurringCheckIntervalMs = 60 * 1000;
inline constexpr int64_t kTimerTaskCheckIntervalMs = 15 * 1000;
// Reminders only ever land on a whole minute, so a 20s tick is comfortably
// precise while staying far cheaper than the 1s clock watcher.
inline constexpr int64_t kCalendarCheckIntervalMs = 20 * 1000;
// How often to pull Google in the background.
inline constexpr int64_t kCalendarSyncIntervalMs = 5 * 60 * 1000;
// A reminder whose moment passed more than this long ago is dropped rather than
// fired. Without it, launching the app after a week away would dump a pile of
// notifications for meetings that already happened.
inline constexpr int64_t kMissedReminderGraceMs = 5 * 60 * 1000;
// An alarm that fired less than this long ago doesn't fire again in the same minute.
inline constexpr int64_t kAlarmRefireGuardMs = 55 * 1000;

struct WatcherAction {
  enum class Kind {
    Notify,                     // title, body
    RingAlert,                  // system alert sound
    MarkAlarmTriggered,         // id = alarm id (applyAlarmTriggered)
    FinishCountdownTimer,       // id = countdown timer id (applyCountdownFinished)
    MarkTaskDeadlineNotified,   // id = task id (deadlineNotifiedAt = now)
    ResetRecurringTask,         // id = task id (status todo, nextDueAt null)
    BroadcastRecurringDue,      // id = task id, title = task name ('todo:recurring-due')
    CheckTimerLinkedTasks,      // id = timer id, value = live elapsed ms (store's checkTimerLinkedTasks)
    MarkReminderFired,          // id = event id, value = occurrence start, minutes
    BroadcastCalendarReminder,  // reminder ('calendar:reminder')
  };
  Kind kind = Kind::Notify;
  std::string id;
  std::string title;
  std::string body;
  int64_t value = 0;
  int minutes = 0;
  Opt<CalendarReminder> reminder;
};

// ---- clock ----------------------------------------------------------------------

// Alarms whose hour:minute matches now and haven't already fired in this same minute.
std::vector<Alarm> findDueAlarms(const std::vector<Alarm>& alarms, TimeMs now);
// markAlarmTriggered's record change.
void applyAlarmTriggered(Alarm& alarm, TimeMs now);
// Running countdown timers whose end has passed.
std::vector<CountdownTimer> findExpiredCountdownTimers(const std::vector<CountdownTimer>& timers, TimeMs now);
// finalizeExpiredCountdownTimers' record change for one timer.
void applyCountdownFinished(CountdownTimer& timer, TimeMs now);
// checkClock().
std::vector<WatcherAction> checkClock(const std::vector<Alarm>& alarms, const std::vector<CountdownTimer>& timers,
                                      TimeMs now);

// ---- deadlines, recurring tasks, timer-linked tasks -------------------------------

std::vector<WatcherAction> checkDeadlines(const std::vector<Task>& tasks, TimeMs now);
std::vector<WatcherAction> checkRecurring(const std::vector<Task>& tasks, TimeMs now);
std::vector<WatcherAction> checkRunningTimers(const std::vector<Timer>& timers, TimeMs now);
// The selection inside store/todo.ts checkTimerLinkedTasks: tasks linked to
// `timerId` whose target the elapsed time has reached and that aren't finished.
std::vector<Id> timerLinkedTasksReached(const std::vector<Task>& tasks, const Id& timerId, int64_t elapsedMs);

// ---- calendar reminders -------------------------------------------------------------

// "<occurrenceStartMs>:<minutes>", the firedReminders entry format (TS: store/calendar.ts
// reminderKey; renamed so it cannot clash with the calendar store port).
std::string calendarReminderKey(TimeMs occurrenceStartMs, int minutes);
std::string describeLead(int minutes);
// toLocaleTimeString(undefined, {hour:'numeric', minute:'2-digit'}) on an en-US
// system: "9:05 AM".
std::string formatTimeEnUs(TimeMs ms);
// 'All day' for all-day events, otherwise `formatTime(startMs)`.
std::string formatEventTime(TimeMs startMs, bool allDay, const std::function<std::string(TimeMs)>& formatTime = {});

// checkReminders(). `formatTime` formats an occurrence start for the
// notification body (default formatTimeEnUs; the app can pass a localised one).
std::vector<WatcherAction> checkReminders(const std::vector<CalendarEvent>& events,
                                          const std::vector<CalendarCollection>& calendars, TimeMs now,
                                          const std::function<std::string(TimeMs)>& formatTime = {});

}  // namespace shiba::core
