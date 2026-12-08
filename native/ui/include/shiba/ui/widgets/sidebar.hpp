// components/Sidebar.tsx: brand, nav sections with expandable children, the
// pinned Settings entry and the UserChip. Reads navItems() and the router.
#pragma once

#include <imgui.h>

namespace shiba::ui {

inline constexpr float kSidebarWidth = 220.0f;

// Draws the sidebar as its own window over [0, height]. Returns the rectangle
// left free for window dragging (the parts not covered by controls are drag
// regions, like -webkit-app-region: drag).
void sidebar(float height);

}  // namespace shiba::ui
