// Count-up timers and their sessions (src/main/store/timers.ts).
//
// Conventions for every header in stores/:
// - Functions take the identity's Database& (from StoreContext::db()).
// - Names and behaviour follow the TypeScript store function of the same name.
// - Where the TypeScript throws ("Timer not found"), these return std::nullopt
//   / false and write nothing. They never throw.
// - Each committed write publishes the matching EventBus topic (events.hpp),
//   after the commit, from the calling thread.
// - Side effects the TypeScript *store* performs (achievement counters,
//   timer-linked tasks) happen inside the same transaction. Side effects the
//   TypeScript *IPC layer* added (main/ipc.ts) stay with the caller; each header
//   lists them.
#pragma once

#include <optional>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// Publishes topics::kTimersChanged.
// Caller side effects (main/ipc.ts): createTimer -> recordTimerCreated();
// deleteTimer -> removeOverlayPin("t:<id>").
std::vector<Timer> listTimers(Database& db);
std::vector<TimerSession> listTimerSessions(Database& db);
bool restoreTimersData(Database& db, const std::vector<Timer>& timers, const std::vector<TimerSession>& sessions);

std::optional<Timer> createTimer(Database& db, const TimerFormInput& input);
std::optional<Timer> updateTimer(Database& db, const Id& id, const TimerFormInput& patch);
bool deleteTimer(Database& db, const Id& id);
std::optional<Timer> startTimer(Database& db, const Id& id);
// Ends the running segment (logging a session and adding timer-usage
// achievement time), then auto-finishes linked tasks whose target was reached.
std::optional<Timer> pauseTimer(Database& db, const Id& id);
std::optional<Timer> resetTimer(Database& db, const Id& id);
// Manual override via the editable clock. Pauses first if running.
std::optional<Timer> setManualTime(Database& db, const Id& id, int64_t ms);

// Indexed queries for stats and detail views (the TypeScript filtered the full
// array). Sessions overlapping [startMs, endMs), in insertion order.
std::vector<TimerSession> listTimerSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs);
std::vector<TimerSession> listTimerSessionsForTimer(Database& db, const Id& timerId);

}  // namespace shiba::core
