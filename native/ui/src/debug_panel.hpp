// Temporary dev-only panel (F12): live theme, font and language switching,
// sidebar state and test toasts. Removed once Settings is ported.
#pragma once

namespace shiba::ui {

void setDebugPanelVisible(bool visible);
void drawDebugPanel();

}  // namespace shiba::ui
