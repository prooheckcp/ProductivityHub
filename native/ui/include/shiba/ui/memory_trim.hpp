// Gives back what only matters while the window is on screen: cached textures,
// image decodes, the stats snapshot. Everything trimmed is rebuilt on demand by
// the first frame that needs it. The app calls trimMemory() once the window has
// been out of sight for a while.
#pragma once

#include <functional>

namespace shiba::ui {

// Registers a cache. `drop` runs on the UI thread, between frames.
void onMemoryTrim(std::function<void()> drop);

// Runs every registered drop and releases every scene and background texture.
// The caller then lets the renderer destroy the released textures
// (WantDestroyNextFrame) and calls ui::endFrame().
void trimMemory();

}  // namespace shiba::ui
