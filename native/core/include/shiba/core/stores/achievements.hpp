// Lifetime achievement counters and unlocks (src/main/store/achievements.ts).
// Unlocking publishes topics::kAchievementsUnlocked with a JSON array of the new
// achievement ids, after the write commits. The popup and the OS notification
// are the UI's / platform's job.
//
// Not ported: applyDevUnlocks (Electron dev builds report everything unlocked).
#pragma once

#include <cstdint>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

AchievementProgress getAchievementProgress(Database& db);
AchievementProgress recordTimerCreated(Database& db);
AchievementProgress recordTaskCompleted(Database& db);
AchievementProgress recordNoteCreated(Database& db);
// Lifetime counter: removing cells never decrements it. delta <= 0 is ignored.
AchievementProgress recordCellsCreated(Database& db, int64_t delta);
// Undo one completion, never revoking an unlocked achievement.
AchievementProgress recordTaskUncompleted(Database& db);
AchievementProgress recordDevToolsUsage(Database& db, int64_t deltaMs);
AchievementProgress recordGamingUsage(Database& db, int64_t deltaMs);
AchievementProgress recordTimerUsage(Database& db, int64_t deltaMs);
AchievementProgress recordCodingUsage(Database& db, int64_t deltaMs);
bool restoreAchievementProgress(Database& db, const AchievementProgress& progress);
// Zeroes the coding counter without revoking unlocked achievements.
bool resetCodingProgress(Database& db);

}  // namespace shiba::core
