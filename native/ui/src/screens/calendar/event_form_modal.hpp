// Port of features/calendar/EventFormModal.tsx + EventFormModal.css: create or
// edit an event, with the recurrence, reminder and linked-task pickers.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::ui::calendar {

using shiba::TimeMs;

class EventFormModal {
 public:
  struct Callbacks {
    // Returns an error message to show, or nullopt on success (the form closes).
    std::function<std::optional<std::string>(const CalendarEventFormInput&)> onSubmit;
    std::function<void()> onDelete;  // null while creating
    std::function<void(const Id&)> onOpenTask;
  };

  // event == nullptr: creating, prefilled with the clicked slot.
  void open(const CalendarEvent* event, TimeMs initialStartMs, bool initialAllDay,
            const std::vector<CalendarCollection>& calendars);
  void close() { open_ = false; }
  bool isOpen() const { return open_; }
  // SHIBA_DEBUG_STATE=calendar.recurrence: a weekly repeat on Mon/Wed, 10 times.
  void debugSeedRecurrence();
  void draw(const std::vector<CalendarCollection>& calendars, const std::vector<Task>& tasks, const Callbacks& cb);

 private:
  enum class RecurrenceEnd { Never, Count, Until };
  std::variant<std::string, CalendarEventFormInput> buildInput() const;

  bool open_ = false;
  bool editing_ = false;
  bool googleLocked_ = false;  // event exists upstream on Google
  int generation_ = 0;         // new ImGui ids per opening (fresh focus/buffers)

  std::string title_;
  Id calendarId_;
  bool allDay_ = false;
  std::string startDate_, startTime_, endDate_, endTime_;
  std::string location_, description_;
  std::optional<std::string> color_;
  std::vector<int> reminders_;
  std::vector<Id> taskIds_;
  std::string taskQuery_;
  std::optional<CalendarRecurrence> recurrence_;
  RecurrenceEnd recurrenceEnd_ = RecurrenceEnd::Never;
  std::optional<std::string> validationError_;
  bool focusTitle_ = false;
};

}  // namespace shiba::ui::calendar
