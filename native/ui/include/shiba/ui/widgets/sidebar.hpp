// components/Sidebar.tsx, reskinned as a floating chrome-glass panel inset 10px
// from the window edges: brand, nav sections with expandable children, the
// pinned Settings entry and the UserChip. Reads navItems() and the router.
#pragma once

#include <imgui.h>

namespace shiba::ui {

inline constexpr float kSidebarWidth = 220.0f;   // the floating panel's width
inline constexpr float kSidebarInset = 10.0f;    // gap between the panel and the window edges
// Width of the column the sidebar takes from the window (inset + panel).
inline constexpr float kSidebarColumn = kSidebarInset + kSidebarWidth;

// Draws the sidebar as its own window; `height` is the window height. Returns the rectangle
// left free for window dragging (the parts not covered by controls are drag
// regions, like -webkit-app-region: drag).
void sidebar(float height);

}  // namespace shiba::ui
