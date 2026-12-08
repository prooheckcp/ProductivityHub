// Port of features/calendar/useCalendar.ts: the calendar page's data and the
// actions it can take. The data is cached here and reloaded only when a store
// publishes a change (calendar, todo, clock, identity); nothing is queried per
// frame. Google calls run on worker threads and come back via MainQueue.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::ui::calendar {

using shiba::TimeMs;

struct SyncedRange {
  TimeMs startMs = 0;
  TimeMs endMs = 0;
};

class CalendarModel {
 public:
  static CalendarModel& get();

  // Once per frame from the screen with the visible window: applies pending
  // reloads and widens the Google sync range (the TS effect).
  void frame(TimeMs windowStartMs, TimeMs windowEndMs);

  const std::vector<CalendarCollection>& calendars() const { return calendars_; }
  const std::vector<CalendarCollection>& writableCalendars() const { return writable_; }
  const std::vector<CalendarEvent>& events() const { return events_; }
  const std::vector<Task>& tasks() const { return tasks_; }
  const std::vector<Category>& categories() const { return categories_; }
  const std::vector<Alarm>& alarms() const { return alarms_; }
  // Null when there is no Google client yet (TS: `google === null`).
  const std::optional<GoogleCalendarState>& google() const { return google_; }
  bool googleAvailable() const;
  bool loading() const { return loading_; }
  const std::optional<std::string>& error() const { return error_; }
  void dismissError() { error_.reset(); }
  // Bumps whenever events, calendars, tasks or alarms change.
  uint64_t version() const { return version_; }

  const CalendarEvent* findEvent(const Id& id) const;

  // ---- Events (errors come back as the store's message) ----
  std::optional<std::string> createEvent(const CalendarEventFormInput& input);
  std::optional<std::string> updateEvent(const Id& id, const CalendarEventFormInput& patch);
  void moveEvent(const Id& id, TimeMs startMs, TimeMs endMs);
  void removeEvent(const Id& id);

  // ---- Calendars ----
  void createCalendar(const std::string& name, const std::string& color);
  void updateCalendar(const Id& id, const core::CalendarPatch& patch);
  void removeCalendar(const Id& id);

  // ---- Google connection ----
  void connectGoogle();
  void disconnectGoogle(std::function<void()> done);
  void syncNow();
  void setCredentials(const std::string& clientId, const std::string& clientSecret);
  void clearCredentials();

 private:
  CalendarModel();
  void reload();
  void refreshGoogleState();
  void runSync(TimeMs startMs, TimeMs endMs);
  void pushIfGoogle(const Id& eventId);
  void touch();

  std::vector<CalendarCollection> calendars_;
  std::vector<CalendarCollection> writable_;
  std::vector<CalendarEvent> events_;
  std::vector<Task> tasks_;
  std::vector<Category> categories_;
  std::vector<Alarm> alarms_;
  std::optional<GoogleCalendarState> google_;
  bool loading_ = true;
  std::optional<std::string> error_;
  uint64_t version_ = 1;

  std::optional<SyncedRange> syncedRange_;
  TimeMs windowStartMs_ = 0;
  TimeMs windowEndMs_ = 0;
  const void* lastGoogleClient_ = nullptr;
};

}  // namespace shiba::ui::calendar
