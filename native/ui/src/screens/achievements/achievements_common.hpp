// features/achievements/categoryIcons.tsx plus the small helpers the
// Achievements page, the unlock toast and Home share.
#pragma once

#include <imgui.h>

#include <string>

#include "shiba/core/models.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::achievements {

// ACHIEVEMENT_CATEGORY_ICONS
IconId categoryIcon(AchievementCategory category);

// new Date(ms).toLocaleDateString() for the en-US locale: "12/8/2026".
std::string localeDate(TimeMs ms);

// The cached lifetime counters (window.api.achievements.get()), reloaded when
// the store publishes a change or the identity switches. UI thread only.
const AchievementProgress& progress();

// A 14/16px green check badge with an optional ring (Home / Achievements cards).
void drawCheckBadge(ImDrawList* dl, ImVec2 center, float size, float checkSize, float ring);
// The opaque "card" colour for cut-out rings around small badges.
ImU32 ringColor();
// Icon colour on a status fill (white, or ink on light fills).
ImU32 onFill(ImU32 fill);

}  // namespace shiba::ui::achievements
