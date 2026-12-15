// Fonts for the overlay's own ImGui context. The main UI's fonts live in the
// main context's atlas, whose textures belong to the main window's renderer, so
// the overlay loads the same system faces into its own atlas. Only the three
// weights the overlay CSS uses (400, 650, 700) are loaded, plus the CJK faces
// merged in for timer names.
#pragma once

#include <imgui.h>

#include <string>
#include <string_view>

#include "shiba/core/models.hpp"

namespace shiba::ui::overlay {

// Builds the fonts into the current context's atlas (call with the overlay
// context current, before its first NewFrame, and again when the choice changes).
void buildOverlayFonts(FontChoice choice, const std::string& language);
void releaseOverlayFonts();

ImFont* ovFont(int cssWeight);
float ovSize(ImFont* f, float cssPx);  // ImGui size whose em equals cssPx
ImVec2 ovTextSize(std::string_view s, float cssPx, int weight);
// Draws one line whose CSS line box (cssPx * lineHeight) starts at `top`.
void ovDrawText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, float cssPx, int weight, ImU32 color,
                float lineHeight = 1.5f, float letterSpacingPx = 0.0f);
std::string ovEllipsize(std::string_view s, float maxWidth, float cssPx, int weight);

}  // namespace shiba::ui::overlay
