// Store functions other stores call from inside their own transaction. They
// throw (DbError / NotFound) and must run with the database lock held.
#pragma once

#include <cstdint>
#include <string>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core::internal {

AchievementProgress loadProgress(Database& db);
// Adds `delta` to the counter for `category`, unlocks what crossed its threshold
// and queues topics::kAchievementsUnlocked for the new ids.
AchievementProgress addToCounter(Database& db, AchievementCategory category, int64_t delta);

void checkTimerLinkedTasks(Database& db, const std::string& timerId, int64_t accumulatedMs);

// Math.round for the non-negative/negative values used by the stores.
int64_t jsRound(double v);

}  // namespace shiba::core::internal
