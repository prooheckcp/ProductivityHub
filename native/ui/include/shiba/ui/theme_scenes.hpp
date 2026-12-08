// Animated effect-theme scenes (theme/themes/*.tsx), drawn over the background
// gradient. Each scene registers itself by the Gradient::decoration id:
//
//   static void drawSakura(const SceneFrame& f) { ... f.dl->AddCircleFilled(...) ... }
//   SHIBA_THEME_SCENE("sakura", drawSakura);
//
// The themes module owns this header's implementation (theme_scenes.cpp) and the
// frame pacing: at most 60 fps, only while the window is visible and focused.
//
// Layering matches components/DecorationOverlay.css: the overlay is a fixed,
// full-window layer at z-index -1 with pointer-events none, so it paints over the
// body gradient (including its 8% darkening) and under everything else. The
// sidebar's background is opaque, so the part of a scene behind it is hidden,
// exactly as in Electron. drawAppBackground() calls drawActiveThemeScene().
//
// Scene rules:
// - Keep all state in the scene's own file; drop it when `restarted` is true
//   (the React component remounted: theme switched in, or the app started).
// - Advance only by `dt` (fixed 1/60 s substeps for code the TS ran once per
//   animation frame; see themes/common/scene_kit.hpp FixedStep). `dt` is 0 while
//   paused, so a paused scene draws its last state and costs one cheap frame.
// - Read input from the SceneFrame fields, not ImGui directly.
#pragma once

#include <imgui.h>

#include <functional>
#include <string>

namespace shiba::ui {

struct SceneFrame {
  ImDrawList* dl;
  ImVec2 min, max;   // area to cover (the whole window)
  double time;       // seconds since the scene started (paused time excluded)
  float dt;          // seconds since the previous scene frame (0 while paused)
  // ---- additions (themes-a) ----
  bool restarted = false;         // first frame of a fresh mount: rebuild all state
  bool paused = false;            // window unfocused or setScenesPaused(true)
  ImVec2 mouse{-9999.0f, -9999.0f};  // pointer in window points; -9999 when outside
  bool mouseDown = false;         // left button pressed this frame (window 'mousedown'/'click')
  // Left button pressed this frame on the wallpaper itself rather than on app UI
  // (theme/themes/backgroundInput.ts isBackgroundEvent).
  bool backgroundMouseDown = false;
};

using ThemeSceneFn = std::function<void(const SceneFrame&)>;

void registerThemeScene(const std::string& decorationId, ThemeSceneFn fn);
bool hasThemeScene(const std::string& decorationId);
// Draws the active theme's scene if it has one; returns true when it drew (the
// implementation then schedules the next animation frame itself).
bool drawActiveThemeScene(ImDrawList* dl, ImVec2 min, ImVec2 max);

// Freezes every scene (no animation frames requested) until set back to false.
// Scenes also pause on their own while the window has no keyboard focus.
void setScenesPaused(bool paused);
bool scenesPaused();

struct ThemeSceneRegistrar {
  ThemeSceneRegistrar(const char* id, ThemeSceneFn fn) { registerThemeScene(id, std::move(fn)); }
};
#define SHIBA_THEME_SCENE_CAT2(a, b) a##b
#define SHIBA_THEME_SCENE_CAT(a, b) SHIBA_THEME_SCENE_CAT2(a, b)
#define SHIBA_THEME_SCENE(id, fn) \
  static const ::shiba::ui::ThemeSceneRegistrar SHIBA_THEME_SCENE_CAT(shibaThemeScene_, __LINE__)(id, fn)

}  // namespace shiba::ui
