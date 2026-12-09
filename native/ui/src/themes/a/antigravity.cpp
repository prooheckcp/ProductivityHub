// theme/themes/antigravity.tsx: a scattered field of colourful dots that winds
// into slow spiral arms, gets pushed away from the cursor and eases back once it
// moves on (inspired by Google's Antigravity page).
#include <cmath>
#include <vector>

#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

constexpr float CELL = 46;
constexpr float JITTER = 0.8f;
constexpr float INFLUENCE_RADIUS = 200;
constexpr float MAX_DISPLACEMENT = 42;
constexpr float EASE = 0.19f;
constexpr float HUE_SPAN = 360;  // full rainbow spread across the field
constexpr float HUE_SPEED = 30;  // degrees per second — lively rainbow drift
// How far (in degrees) a dot's hue is shoved when the cursor is right on it, so
// the color visibly ripples around the pointer, not just brightens.
constexpr float HUE_MOUSE_SHIFT = 150;
// Spiral swirl: every dot orbits the screen center, but inner dots turn faster
// than outer ones (differential rotation), so the field winds into spiral arms.
constexpr float SPIRAL_SPEED = 0.16f;
// How much the orbit slows with distance from center — larger = tighter winding.
constexpr float SPIRAL_FALLOFF = 420;

struct Dot {
  float angle, dist;  // polar anchor around the screen center
  float baseX, baseY;
  float x, y;
  float radius;
  float hue;
  float phase;
};

struct State {
  std::vector<Dot> dots;
  float width = 0, height = 0;
  FixedStep step;
} g;

void buildField(float width, float height) {
  g.width = width;
  g.height = height;
  const int cols = static_cast<int>(std::ceil(width / CELL)) + 1;
  const int rows = static_cast<int>(std::ceil(height / CELL)) + 1;
  const float cx = width / 2, cy = height / 2;
  g.dots.clear();
  for (int row = 0; row < rows; row++) {
    for (int col = 0; col < cols; col++) {
      const float jitterX = static_cast<float>(random() - 0.5) * CELL * JITTER;
      const float jitterY = static_cast<float>(random() - 0.5) * CELL * JITTER;
      const float x = col * CELL + jitterX;
      const float y = row * CELL + jitterY;
      const float rx = x - cx, ry = y - cy;
      g.dots.push_back(Dot{std::atan2(ry, rx), std::hypot(rx, ry), x, y, x, y, 1 + static_cast<float>(random()) * 2.2f,
                           (x / width + y / height) * HUE_SPAN, static_cast<float>(random()) * kPi * 2});
    }
  }
}

void drawAntigravity(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted || width != g.width || height != g.height) {
    buildField(width, height);
    g.step.reset();
  }
  const float elapsed = static_cast<float>(f.time);
  const float globalHue = elapsed * HUE_SPEED;
  const float cx = width / 2, cy = height / 2;
  const float mx = f.mouse.x - f.min.x, my = f.mouse.y - f.min.y;
  const int steps = g.step.advance(f.dt);
  ImDrawList* dl = f.dl;
  const ImVec2 o = f.min;

  // Atmosphere (reskin): two faint nebula clouds drifting slowly on their own
  // orbits behind the dots, a far layer that gives the field depth, plus a soft
  // light that follows the pointer. All glow sprites: a handful of quads.
  {
    const float t = elapsed;
    glowEllipse(dl, ImVec2(o.x + width * (0.30f + 0.06f * std::sin(t * 0.05f)), o.y + height * (0.36f + 0.05f * std::cos(t * 0.04f))),
                width * 0.42f, height * 0.34f, hsl(std::fmod(250 + globalHue * 0.15f, 360.0f), 70, 55, 0.16f), 0.3f);
    glowEllipse(dl, ImVec2(o.x + width * (0.72f + 0.05f * std::cos(t * 0.045f)), o.y + height * (0.66f + 0.06f * std::sin(t * 0.035f))),
                width * 0.40f, height * 0.32f, hsl(std::fmod(310 + globalHue * 0.15f, 360.0f), 70, 55, 0.13f), -0.4f);
    if (mx > -9000.0f) glow(dl, ImVec2(f.mouse.x, f.mouse.y), INFLUENCE_RADIUS * 1.1f, hsl(std::fmod(globalHue, 360.0f), 80, 70, 0.10f));
  }

  for (Dot& dot : g.dots) {
    // Wind the dot around the center; inner dots turn faster than outer
    // ones, so straight rows curl into slow spiral arms over time.
    const float spin = (elapsed * SPIRAL_SPEED * SPIRAL_FALLOFF) / (dot.dist + SPIRAL_FALLOFF);
    dot.baseX = cx + std::cos(dot.angle + spin) * dot.dist;
    dot.baseY = cy + std::sin(dot.angle + spin) * dot.dist;

    const float dx = dot.baseX - mx, dy = dot.baseY - my;
    const float dist = std::hypot(dx, dy);
    float targetX = dot.baseX, targetY = dot.baseY, strength = 0;
    if (dist < INFLUENCE_RADIUS) {
      strength = 1 - dist / INFLUENCE_RADIUS;
      strength = strength * strength * (3 - 2 * strength);  // smoothstep: a softer edge to the push
      const float angle = std::atan2(dy, dx);
      targetX = dot.baseX + std::cos(angle) * strength * MAX_DISPLACEMENT;
      targetY = dot.baseY + std::sin(angle) * strength * MAX_DISPLACEMENT;
    }
    for (int i = 0; i < steps; ++i) {  // the TS eases once per animation frame
      dot.x += (targetX - dot.x) * EASE;
      dot.y += (targetY - dot.y) * EASE;
    }

    // Depth from size: small dots read as far away (dimmer, cooler), big ones near.
    const float depth = (dot.radius - 1.0f) / 2.2f;  // 0 far .. 1 near
    const float twinkle = 0.8f + 0.2f * std::sin(elapsed * 2.2f + dot.phase);
    // Hue = per-dot base + global rainbow drift + a strong local shove near
    // the cursor, so colors swirl around the pointer.
    const float hue = std::fmod(dot.hue + globalHue + strength * HUE_MOUSE_SHIFT + 360, 360.0f);
    const float lightness = 62 + strength * 20 + depth * 6;
    const float saturation = std::fmin(100.0f, 80 + strength * 20);
    const float alpha = std::fmin(1.0f, (0.46f + depth * 0.26f + strength * 0.5f) * twinkle);
    const float r = dot.radius + strength * 3.5f;
    const ImVec2 p(o.x + dot.x, o.y + dot.y);
    const ImU32 col = hsl(hue, saturation, lightness, alpha);
    // Soft halo on near dots and on the ones the cursor is pushing.
    const float halo = depth > 0.6f ? 0.26f * twinkle : 0.0f;
    if (halo + strength > 0.05f) glow(dl, p, r * (3.2f + strength * 2.0f), alphaMul(col, std::fmin(0.6f, halo + strength * 0.45f)));
    scene::dot(dl, p, r, col);
  }
}

SHIBA_THEME_SCENE("antigravity", drawAntigravity);

}  // namespace
}  // namespace shiba::ui
