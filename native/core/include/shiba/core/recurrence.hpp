// Recurring to-do tasks (src/shared/recurrence.ts).
#pragma once

#include <optional>
#include <string>

#include "shiba/core/models.hpp"

namespace shiba::core {

// A completed recurring task resets this long BEFORE its full period elapses, so
// completing it a little early still counts as "on time". A daily task (24 h)
// resets 4 h early, 20 h after completion.
inline constexpr int64_t kRecurrenceToleranceMs = 4LL * 60 * 60 * 1000;

Recurrence emptyRecurrence(RecurrenceMode mode = RecurrenceMode::Daily);

// Whether a recurrence is usable: custom modes need at least one day.
bool isRecurrenceValid(const std::optional<Recurrence>& recurrence);

// When a task completed at `completedAt` should reset back to 'todo', with the
// tolerance applied. 'monthly' is a 30-day approximation; custom schedules use
// the next matching local calendar day (starting the day after completion).
TimeMs computeNextDueAt(const Recurrence& recurrence, TimeMs completedAt);

// "Daily", "Every 2 weeks", "Mon · Wed · Fri", "Day 1, 15", ...
std::string describeRecurrence(const Recurrence& recurrence);

}  // namespace shiba::core
