// components/Sidebar.tsx, reskinned Linear / Raycast style: a full-height solid
// panel attached to the window's left edge with a 1px right hairline: brand,
// nav sections with expandable children, the pinned Settings entry and the
// UserChip. Reads navItems() and the router.
#pragma once

#include <imgui.h>

namespace shiba::ui {

inline constexpr float kSidebarWidth = 220.0f;   // the panel's width
inline constexpr float kSidebarInset = 0.0f;     // attached: no gap to the window edges
// Width of the column the sidebar takes from the window (inset + panel).
inline constexpr float kSidebarColumn = kSidebarInset + kSidebarWidth;

// Draws the sidebar as its own window; `height` is the window height. Returns the rectangle
// left free for window dragging (the parts not covered by controls are drag
// regions, like -webkit-app-region: drag).
void sidebar(float height);

}  // namespace shiba::ui
