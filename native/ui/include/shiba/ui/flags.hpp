// Country flags, from one sheet (assets/images/flags.png) loaded on first use.
#pragma once

#include <imgui.h>

#include <string_view>

namespace shiba::ui {

inline constexpr float kFlagW = 20.0f, kFlagH = 15.0f;  // points; the sheet is 2x

bool hasFlag(std::string_view iso2);
// Draws the flag of a two-letter country code (any case) with its top-left at
// `pos`: rounded, with a faint outline so white flags keep an edge. False when
// there is no such flag.
bool drawFlag(ImDrawList* dl, std::string_view iso2, ImVec2 pos, float alpha = 1.0f);

}  // namespace shiba::ui
