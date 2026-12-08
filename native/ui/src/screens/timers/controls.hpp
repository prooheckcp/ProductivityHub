// Small drawing and input helpers shared by the Time Tracker and Clock screens
// (both owned by the screens-timers agent). Candidates for ui/widgets/ later:
// see the agent report.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <string>
#include <string_view>

#include "shiba/ui/text.hpp"

namespace shiba::ui::timers {

// A clickable rectangle at an absolute position (the app's many custom
// <button>s). No layout: the caller advances the cursor. `allowOverlap` lets a
// later item drawn on top (an overlay button on a card) take the hover.
struct Press {
  bool hovered = false;
  bool held = false;
  bool pressed = false;
};
Press pressable(const char* id, const ImRect& bb, bool disabled = false, bool allowOverlap = false);

// font-variant-numeric: tabular-nums: digits sit in equal-width cells, so a
// ticking clock does not jitter. Returns the width.
float tabularWidth(std::string_view s, float size, int weight);
float drawTabular(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style);

// Distance from the top of a CSS line box to the text baseline.
float baselineOffset(float size, int weight, float lineHeight);

// <input type="number"> with centred text (text-align: center), digits only.
struct NumberFieldStyle {
  float width = 80.0f;
  float fontSize = 16.0f;
  int fontWeight = 650;
  float padY = 8.0f;
  float rounding = 8.0f;
  int maxChars = 6;
};
bool numberField(const char* id, std::string* value, const NumberFieldStyle& style);

// A .btn ghost button whose text keeps a fixed colour (the forms' red "Delete").
bool coloredGhostButton(std::string_view label, ImU32 color);

// Multiplies the alpha of every vertex added to `dl` since `vtxStart` (CSS opacity on a subtree).
void fadeVertices(ImDrawList* dl, int vtxStart, float alpha);

// box-shadow: 0 0 0 <spread> <color>: a ring hugging a rounded box.
void drawRing(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float spread, ImU32 color);

// grid-template-columns: repeat(auto-fill, minmax(<minW>, 1fr)).
int gridColumns(float avail, float minW, float gap);

std::string trimmed(std::string_view s);

// autoFocus: call right before an input; focuses it once while *pending is true.
void focusOnAppear(bool* pending);

}  // namespace shiba::ui::timers
