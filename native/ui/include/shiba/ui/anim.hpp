// Short eased animations standing in for CSS transitions and keyframes. Each
// call returns the current value and keeps requesting frames only while the
// value is still moving, so an idle screen costs nothing.
#pragma once

#include <imgui.h>

namespace shiba::ui {

// CSS timing functions used by the stylesheets.
enum class Ease {
  Linear,
  Ease,        // cubic-bezier(.25, .1, .25, 1)
  EaseOut,     // cubic-bezier(0, 0, .58, 1)
  EaseInOut,   // cubic-bezier(.42, 0, .58, 1)
  Spring,      // cubic-bezier(.2, .8, .2, 1): the app's lift/entrance curve
  Overshoot,   // cubic-bezier(.34, 1.56, .64, 1): sidebar "pop"
};

float ease(Ease e, float t);

// Value that transitions toward `target` over `durationMs` whenever the target
// changes (a CSS `transition`). The first call snaps to the target.
float tween(ImGuiID id, float target, float durationMs, Ease e = Ease::Ease);
// Progress 0..1 of a one-shot animation started by `trigger` turning true
// (a CSS animation on :hover). Returns -1 when not playing.
float oneShot(ImGuiID id, bool trigger, float durationMs);

}  // namespace shiba::ui
