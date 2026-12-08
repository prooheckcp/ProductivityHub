// Pieces of the Settings page (pages/Settings.tsx + features/settings/*).
#pragma once

#include <imgui.h>

#include <functional>
#include <string>
#include <vector>

#include "shiba/ui/icons.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::settings {

// .settings__section-title: icon (accent) + 14.5px/650 heading, gap 8.
void sectionTitle(IconId icon, float iconSize, const std::string& title);
// .settings__section-description: margin 4px 0 18px, 13px secondary, max-width 520.
void sectionDescription(const std::string& text);
// .settings__label: 13px/600, margin-bottom 10.
void sectionLabel(const std::string& text);
// .settings__status: margin-top 12, 12.5px secondary.
void statusLine(const std::string& text, ImU32 color = 0);
// .settings__toggle-row (max-width 320, padding 10px 4px) with the 40x24 switch.
// Returns true when clicked (interactive rows only).
bool toggleRow(const char* id, const std::string& label, bool on, bool interactive = true);

// features/settings/GradientPicker.tsx
void gradientPicker(const char* id, const std::string& label, const std::string& value,
                    const std::vector<const Gradient*>& options, const std::function<void(const std::string&)>& onChange);

// features/settings/themePreviews.ts: true when a painted postcard exists.
bool hasThemePreview(const std::string& themeId);
void paintThemePreview(const std::string& themeId, ImDrawList* dl, ImVec2 min, ImVec2 max);

// features/settings/AccountSettings.tsx, WakaTimeImportCard.tsx
void accountSettingsCard();
void wakaTimeImportCard();
// Called when the Settings screen is shown again after another route (the React
// card remounts and bootstraps again).
void wakaTimeCardUnmounted();

// Applies `fn` to every vertex colour added to `dl` since `vtxStart` (CSS filter).
void filterVertexColors(ImDrawList* dl, int vtxStart, ImU32 (*fn)(ImU32));
// Masks the corners of [min, max] to `rounding` by painting `background` over
// them (overflow: hidden on a solid parent).
void maskCorners(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 background);

}  // namespace shiba::ui::settings
