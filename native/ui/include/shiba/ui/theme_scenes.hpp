// Animated effect-theme scenes (theme/themes/*.tsx), drawn over the background
// gradient. Each scene registers itself by the Gradient::decoration id:
//
//   static void drawSakura(const SceneFrame& f) { ... f.dl->AddCircleFilled(...) ... }
//   SHIBA_THEME_SCENE("sakura", drawSakura);
//
// The themes module owns this header's implementation (theme_scenes.cpp) and the
// frame pacing: at most 60 fps, only while the window is visible and focused.
#pragma once

#include <imgui.h>

#include <functional>
#include <string>

namespace shiba::ui {

struct SceneFrame {
  ImDrawList* dl;
  ImVec2 min, max;   // area to cover (the whole window)
  double time;       // seconds since the scene started
  float dt;          // seconds since the previous scene frame
};

using ThemeSceneFn = std::function<void(const SceneFrame&)>;

void registerThemeScene(const std::string& decorationId, ThemeSceneFn fn);
bool hasThemeScene(const std::string& decorationId);
// Draws the active theme's scene if it has one; returns true when it drew (the
// implementation then schedules the next animation frame itself).
bool drawActiveThemeScene(ImDrawList* dl, ImVec2 min, ImVec2 max);

struct ThemeSceneRegistrar {
  ThemeSceneRegistrar(const char* id, ThemeSceneFn fn) { registerThemeScene(id, std::move(fn)); }
};
#define SHIBA_THEME_SCENE_CAT2(a, b) a##b
#define SHIBA_THEME_SCENE_CAT(a, b) SHIBA_THEME_SCENE_CAT2(a, b)
#define SHIBA_THEME_SCENE(id, fn) \
  static const ::shiba::ui::ThemeSceneRegistrar SHIBA_THEME_SCENE_CAT(shibaThemeScene_, __LINE__)(id, fn)

}  // namespace shiba::ui
