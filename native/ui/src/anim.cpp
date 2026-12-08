#include "shiba/ui/anim.hpp"

#include <cmath>
#include <unordered_map>

#include "shiba/ui/redraw.hpp"

namespace shiba::ui {
namespace {

// Solves a CSS cubic-bezier(x1, y1, x2, y2) for y at time x.
float cubicBezier(float x1, float y1, float x2, float y2, float x) {
  auto bez = [](float a, float b, float t) {
    const float u = 1 - t;
    return 3 * u * u * t * a + 3 * u * t * t * b + t * t * t;
  };
  float lo = 0, hi = 1, t = x;
  for (int i = 0; i < 24; ++i) {
    const float v = bez(x1, x2, t);
    if (std::fabs(v - x) < 1e-4f) break;
    if (v < x) lo = t; else hi = t;
    t = (lo + hi) * 0.5f;
  }
  return bez(y1, y2, t);
}

struct Tween {
  float from = 0, to = 0, value = 0;
  double start = 0;
  bool init = false;
};

struct Shot {
  bool prev = false;
  double start = -1;
};

std::unordered_map<ImGuiID, Tween> g_tweens;
std::unordered_map<ImGuiID, Shot> g_shots;

}  // namespace

float ease(Ease e, float t) {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  switch (e) {
    case Ease::Linear: return t;
    case Ease::Ease: return cubicBezier(0.25f, 0.1f, 0.25f, 1.0f, t);
    case Ease::EaseOut: return cubicBezier(0.0f, 0.0f, 0.58f, 1.0f, t);
    case Ease::EaseInOut: return cubicBezier(0.42f, 0.0f, 0.58f, 1.0f, t);
    case Ease::Spring: return cubicBezier(0.2f, 0.8f, 0.2f, 1.0f, t);
    case Ease::Overshoot: return cubicBezier(0.34f, 1.56f, 0.64f, 1.0f, t);
  }
  return t;
}

float tween(ImGuiID id, float target, float durationMs, Ease e) {
  Tween& tw = g_tweens[id];
  const double now = ImGui::GetTime();
  if (!tw.init) {
    tw = Tween{target, target, target, now, true};
    return target;
  }
  if (target != tw.to) {
    tw.from = tw.value;
    tw.to = target;
    tw.start = now;
  }
  const float p = durationMs <= 0 ? 1.0f : static_cast<float>((now - tw.start) * 1000.0 / durationMs);
  tw.value = p >= 1.0f ? tw.to : tw.from + (tw.to - tw.from) * ease(e, p);
  if (p < 1.0f) requestRedraw();
  return tw.value;
}

float oneShot(ImGuiID id, bool trigger, float durationMs) {
  Shot& s = g_shots[id];
  const double now = ImGui::GetTime();
  if (trigger && !s.prev) s.start = now;
  s.prev = trigger;
  if (s.start < 0) return -1;
  const float p = static_cast<float>((now - s.start) * 1000.0 / durationMs);
  if (p >= 1.0f) {
    s.start = -1;
    return -1;
  }
  requestRedraw();
  return p;
}

}  // namespace shiba::ui
