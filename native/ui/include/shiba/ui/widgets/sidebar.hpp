// The sidebar: a floating, slightly see-through panel of frosted glass at the
// window's left edge. Brand, the pages in labelled groups with coloured icon
// tiles and expandable children, then the account chip with Settings beside it.
// Reads navItems() and the router.
#pragma once

#include <imgui.h>

namespace shiba::ui {

inline constexpr float kSidebarWidth = 212.0f;   // the panel's width
inline constexpr float kSidebarInset = 8.0f;     // gap to the window edges
// Width of the column the sidebar takes from the window (inset + panel).
inline constexpr float kSidebarColumn = kSidebarInset + kSidebarWidth;

// Draws the sidebar as its own window; `height` is the window height. Returns the rectangle
// left free for window dragging (the parts not covered by controls are drag
// regions, like -webkit-app-region: drag).
void sidebar(float height);

}  // namespace shiba::ui
