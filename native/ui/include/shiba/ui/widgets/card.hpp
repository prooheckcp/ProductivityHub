// components/Card.tsx, reskinned: a frosted glass panel (glass.hpp) with a 16px
// radius, hairline border, inner top highlight, layered shadows and a gentle
// hover lift (translateY(-2px) + deeper shadow).
#pragma once

#include <imgui.h>

#include "shiba/ui/glass.hpp"

namespace shiba::ui {

struct CardOptions {
  ImVec2 padding = ImVec2(20.0f, 18.0f);  // inner padding
  float width = 0.0f;                      // 0: all available width
  float minHeight = 0.0f;
  bool lift = true;                        // hover: the border brightens (flat skin: no movement)
  ImU32 background = 0;                    // 0: glass tint; otherwise drawn over the glass (opaque = solid card)
  float rounding = 0.0f;                   // 0: radiusLg (10)
  // ---- reskin additions ----
  GlassLevel level = GlassLevel::Card;     // which glass tint
  bool glass = true;                       // false: plain tinted surface (no blur sample)
  bool hoverHighlight = false;             // clickable cards: a faint fill on hover
};

// Content between beginCard/endCard is laid out inside the padding with the
// card's inner width as the available width. Returns the card's id.
ImGuiID beginCard(const char* id, const CardOptions& options = {});
// Returns true when the card was clicked (anywhere not taken by a widget).
bool endCard();

// beginCard with the hover lift off: a static glass section.
ImGuiID beginGlassCard(const char* id, CardOptions options = {});
bool endGlassCard();

}  // namespace shiba::ui
