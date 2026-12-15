// Small drawing and hit-testing helpers shared by the calendar views. The views
// lay themselves out like the CSS grids they port (absolute rectangles), so most
// of these work on explicit rectangles instead of the ImGui cursor.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "shiba/ui/icons.hpp"
#include "shiba/ui/text.hpp"

namespace shiba::ui::calendar {

// "#rrggbb" from core::calendarColorHex -> ImU32.
ImU32 colorOf(const std::string& hex);
// calendarColorHex(key) as ImU32.
ImU32 paletteColor(const std::optional<std::string>& key);

// ASCII upper-casing (text-transform: uppercase on the English labels).
std::string upper(std::string_view s);
// Text with CSS letter-spacing in em. Returns the drawn width.
float drawSpacedText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style, float letterSpacingEm);
float spacedTextWidth(std::string_view s, float size, int weight, float letterSpacingEm);
// Distance from the top of a CSS line box to the text baseline.
float baselineOffset(float size, int weight, float lineHeight);
// Plain one-line text width.
float textWidth(std::string_view s, float size, int weight);

// Word-wraps `s` into at most `maxLines` lines of `width`; the last line gets an
// ellipsis when text was cut (-webkit-line-clamp).
std::vector<std::string> wrapLines(std::string_view s, float width, float size, int weight, int maxLines);

// An invisible button over an absolute rectangle that does not move the layout
// cursor. `overlap` lets later items (chips over a cell) take the hover.
struct Hit {
  bool pressed = false;   // clicked (released over it)
  bool hovered = false;
  bool held = false;
  bool activated = false; // mouse went down on it this frame
};
Hit hitRect(const char* id, const ImRect& r, bool overlap = false);
Hit hitRect(ImGuiID id, const ImRect& r, bool overlap = false);

// A bordered "box" button laid out at the cursor (the toolbar's step/today
// buttons, the form's toggles, weekday and reminder pills...).
struct BoxStyle {
  ImVec2 padding = ImVec2(12, 5);
  float radius = 8.0f;
  float fontSize = 12.5f;
  int weight = 600;
  float lineHeight = 1.5f;
  float width = 0.0f;  // 0 = fit content
  float height = 0.0f; // 0 = from padding and line box
  ImU32 bg = 0, bgHover = 0;
  ImU32 border = 0, borderHover = 0;  // 0 = no border
  ImU32 text = 0, textHover = 0;
  bool gradient = false;  // --accent-gradient fill
  std::optional<IconId> icon;
  float iconSize = 13.0f;
  float iconGap = 6.0f;
  bool centered = true;
  bool disabled = false;
};
ImVec2 boxSize(std::string_view label, const BoxStyle& s);
bool boxButton(const char* id, std::string_view label, const BoxStyle& s);

// Rich text: runs of different weights wrapped together (<strong> inside a <p>).
struct Run {
  std::string text;
  int weight = 400;
};
// Lays out at the cursor as one item. Returns its height.
float richText(const std::vector<Run>& runs, float size, ImU32 color, float lineHeight, float wrapWidth);

// A colour swatch with the .calendar-sidebar__color / .event-form__color look.
void drawSwatch(ImDrawList* dl, ImVec2 min, float size, ImU32 color, bool active);

// Opens a URL in the browser (ImGui's platform hook, SDL_OpenURL underneath).
void openExternal(const char* url);

}  // namespace shiba::ui::calendar
