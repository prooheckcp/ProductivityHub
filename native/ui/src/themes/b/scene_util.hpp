// Shared bits for the themes-b scenes: Math.random, fixed 60 Hz stepping for
// the scenes whose TypeScript physics advance once per animation frame, the
// pointer (backgroundInput.ts), and the localStorage-style best scores.
#pragma once

#include <imgui.h>

#include <string>

#include "shiba/ui/theme_scenes.hpp"

namespace shiba::ui::themes_b {

// Math.random() in [0, 1).
float rnd();
// min + Math.random() * (max - min)
inline float rnd(float lo, float hi) { return lo + rnd() * (hi - lo); }

// The TypeScript scenes that move things "per frame" assumed requestAnimationFrame
// at 60 Hz. This turns elapsed time into whole 60 Hz steps (capped, so a long
// stall does not fast-forward the game).
struct FixedStep {
  double acc = 0.0;
  int steps(float dt, int maxSteps = 6);
};

// True when the scene should rebuild its state: first frame, a fresh mount
// (SceneFrame::restarted: React remounts the component when the theme is
// switched in) or the area changed size (the window "resize" listener).
struct SceneLife {
  ImVec2 size{0, 0};
  bool started = false;
  bool needsBuild(const SceneFrame& f);
};

// Pointer state in canvas coordinates (relative to SceneFrame::min), from the
// SceneFrame input fields.
struct Pointer {
  bool valid = false;       // the cursor is inside the window
  ImVec2 pos{-9999, -9999};
  bool moved = false;       // mousemove this frame
  bool down = false;        // mousedown / click this frame (left button)
  bool backgroundDown = false;  // ...and it landed on the wallpaper (isBackgroundEvent)
  bool overBackground = false;  // the cursor rests over the wallpaper, not UI
};
// `lastMouse` is the scene's own memory of the previous pointer position.
Pointer readPointer(const SceneFrame& f, ImVec2& lastMouse);

// backgroundInput.ts isBackgroundEvent() for pointer moves (SceneFrame only
// classifies presses): not over a widget, the sidebar, a popup or a floating
// window. Same rules as the runtime's press check.
bool pointerOverBackground();
// mouseup anywhere (platformer's jump cut). SceneFrame has no release field.
bool mouseReleased();

// window.localStorage best scores ('productivityhub.pacman.best', ...), kept in
// <userData>/theme-scores.json.
int readBest(const char* key);
void writeBest(const char* key, int value);

// String(n).padStart(width, '0')
std::string padNumber(int n, int width);

}  // namespace shiba::ui::themes_b
