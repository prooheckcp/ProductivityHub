// components/Card.tsx + Card.css: tinted surface, 18px radius, stroke derived
// from the tint, shadow-sm, and the hover "lift" (translateY(-4px) + shadow-md).
#pragma once

#include <imgui.h>

namespace shiba::ui {

struct CardOptions {
  ImVec2 padding = ImVec2(22.0f, 20.0f);  // padding: 20px 22px
  float width = 0.0f;                      // 0: all available width
  float minHeight = 0.0f;
  bool lift = true;                        // .card:hover lift
  ImU32 background = 0;                    // 0: --surface
  float rounding = 0.0f;                   // 0: --radius-lg
};

// Content between beginCard/endCard is laid out inside the padding with the
// card's inner width as the available width. Returns the card's id.
ImGuiID beginCard(const char* id, const CardOptions& options = {});
// Returns true when the card was clicked (anywhere not taken by a widget).
bool endCard();

}  // namespace shiba::ui
