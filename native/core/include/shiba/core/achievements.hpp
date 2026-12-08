// Achievement catalogue and evaluation (src/shared/achievements.ts).
// Lifetime counters, independent of the current timers/tasks lists: deleting a
// timer or task later must not undo an already-earned achievement.
#pragma once

#include <cstdint>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

// ACHIEVEMENT_DEFS, in the TypeScript order.
const std::vector<AchievementDef>& achievementDefs();

// The counter an achievement category is measured against (currentFor).
int64_t achievementCurrentFor(const AchievementProgress& progress, AchievementCategory category);

// describeAchievements: one summary per definition, progress = min(1, current/threshold).
std::vector<AchievementSummary> describeAchievements(const AchievementProgress& progress);

}  // namespace shiba::core
