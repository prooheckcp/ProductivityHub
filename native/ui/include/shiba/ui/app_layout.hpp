// layouts/AppLayout.tsx: themed background, sidebar (collapsible), the content
// area (padding 32px 40px, scrolls) with the current route, the floating
// widgets, the "show sidebar" and "wallpaper only" pills, and toasts.
#pragma once

namespace shiba::ui {

void drawAppLayout();

// For the window hit-test: true when (x, y) (window points) is in a drag region
// (-webkit-app-region: drag) as of the last frame: the sidebar, away from controls.
bool isWindowDragPoint(float x, float y);

// Marks the last submitted item as -webkit-app-region: no-drag. The hit-test
// can't rely on hover: SDL drops mouse motion inside a drag region, so a control
// there would never become hovered.
void markNoDrag();


}  // namespace shiba::ui
