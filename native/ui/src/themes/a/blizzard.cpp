// theme/themes/blizzard.tsx: a snowstorm blowing across a frozen valley. Two
// ranges of snow-capped mountains fade back into the haze, dark pines stand on
// the snowfield, and a stack of supply crates and a snowman sit half-buried in
// the drift at the bottom. The landscape is deterministic (seeded RNG).
//
// The TS bakes the valley into an offscreen canvas and blits it at 82% opacity.
// Here it is tessellated once per size into a StaticLayer and replayed, with the
// 82% applied per shape; overlaps therefore let slightly more of the
// shape underneath show through than a single group opacity would.
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

// --- Storm tuning ------------------------------------------------------------
constexpr float BASE_WIND = 5;    // steady horizontal push (positive = blowing right)
constexpr float WIND_SWAY = 2.2f; // slow oscillation on top of the base wind
constexpr float GUST_MAX = 10;    // how hard a violent gust can spike
constexpr float GUST_EASE = 0.015f;  // how quickly the wind chases a new gust target
constexpr float FALL_MIN = 90;    // px/s downward for the most distant flakes
constexpr float FALL_SPAN = 240;  // extra px/s for the nearest flakes
constexpr float STREAK = 0.045f;  // seconds of motion drawn as a flake's motion-blur streak

// A soft icy blue-white rather than pure white.
ImU32 snow(float a) { return rgbaf(206, 222, 244, a); }

// --- Landscape palette -------------------------------------------------------
const ImU32 FAR_ROCK = rgbaf(148, 172, 208, 0.28f);
const ImU32 FAR_CAP = rgbaf(226, 238, 255, 0.42f);
const ImU32 NEAR_ROCK = css("#1a2946");
const ImU32 NEAR_SHADE = css("#131f36");
const ImU32 NEAR_CAP = rgbaf(230, 240, 255, 0.88f);
const ImU32 PINE_DARK = css("#0d1a2e");
const ImU32 CRATE_WOOD = css("#8a5f38");
const ImU32 CRATE_DARK = css("#6b4527");
const ImU32 CRATE_LINE = rgbaf(48, 28, 14, 0.55f);

struct Flake {
  float x, y;
  float depth;  // 0 (far, small, slow) → 1 (near, big, fast)
  float wobblePhase, wobbleSpeed;
  float vx = 0, fall = 0;  // last velocity, for the streak
};

struct State {
  float width = 0, height = 0;
  std::vector<Flake> flakes;
  // Snow piled along the bottom — a bumpy profile that slowly grows as the
  // storm "deposits" snow, capped so it never climbs into page content.
  std::vector<float> drift;
  float driftMax = 0;
  // wind state — a base sway plus a gust that chases a randomized target.
  float gust = 0, gustTarget = 0, gustCountdown = 0;
  float gustNorm = 0;
  double simTime = 0;
  FixedStep step;
  StaticLayer valley;  // the seeded landscape, tessellated once per size
} g;

Flake makeFlake(bool spawnAnywhere) {
  const float depth = std::pow(static_cast<float>(random()), 1.5f);  // bias toward distant flakes
  Flake f{};
  f.x = rnd(-40, g.width);
  f.y = spawnAnywhere ? rnd(0, g.height) : rnd(-g.height * 0.3f, -10);
  f.depth = depth;
  f.wobblePhase = rnd(0, kPi * 2);
  f.wobbleSpeed = rnd(1.5f, 4);
  return f;
}

// --- landscape -------------------------------------------------------------

// One mountain: an asymmetric triangle with a shaded lee face and, when a cap
// color is given, a snow cap whose lower edge is notched by a few rock-colored
// teeth so it doesn't read as a flat stripe.
void drawMountain(Painter& c, SeededRng& rng, float x, float baseY, float halfW, float apexY, ImU32 rock, ImU32 shade,
                  ImU32 cap) {
  const float lean = (rng.f() - 0.5f) * halfW * 0.4f;
  const float ax = x + lean;
  const float total = baseY - apexY;

  c.beginPath();
  c.moveTo(x - halfW, baseY);
  c.lineTo(ax, apexY);
  c.lineTo(x + halfW, baseY);
  c.closePath();
  c.fill(rock);

  // lee face — the downwind side sits in shadow
  c.beginPath();
  c.moveTo(ax, apexY);
  c.lineTo(x + halfW, baseY);
  c.lineTo(ax + halfW * 0.15f, baseY);
  c.closePath();
  c.fill(shade);

  if (!cap) return;
  const float capFrac = 0.2f + rng.f() * 0.16f;
  const float capY = apexY + total * capFrac;
  const float lx = ax - (ax - (x - halfW)) * capFrac;
  const float rx = ax + (x + halfW - ax) * capFrac;
  c.beginPath();
  c.moveTo(ax, apexY);
  c.lineTo(rx, capY);
  c.lineTo(lx, capY);
  c.closePath();
  c.fill(cap);
  // notches biting up into the snowline
  const int teeth = 3;
  for (int i = 0; i < teeth; i++) {
    const float t = (i + 0.5f) / teeth;
    const float tx = lx + (rx - lx) * t;
    const float tw = (rx - lx) / (teeth * 2.6f);
    c.beginPath();
    c.moveTo(tx - tw, capY + 1);
    c.lineTo(tx, capY - total * capFrac * (0.22f + rng.f() * 0.26f));
    c.lineTo(tx + tw, capY + 1);
    c.closePath();
    c.fill(rock);
  }
}

void drawPine(Painter& c, SeededRng& rng, float x, float baseY, float h) {
  const float w = h * (0.4f + rng.f() * 0.14f);
  c.fillRect(x - h * 0.03f, baseY - h * 0.18f, h * 0.06f, h * 0.18f, css("#3a2617"));
  const int tiers = 4;
  for (int i = 0; i < tiers; i++) {
    const float t = static_cast<float>(i) / tiers;
    const float apexY = baseY - h + h * 0.5f * t;
    const float bottomY = baseY - h * 0.14f - h * 0.62f * t;
    const float halfW = (w / 2) * (1 - t * 0.42f);
    c.beginPath();
    c.moveTo(x, apexY);
    c.lineTo(x + halfW, bottomY);
    c.lineTo(x - halfW, bottomY);
    c.closePath();
    c.fill(PINE_DARK);
    // snow settled on the windward edge of each tier
    c.beginPath();
    c.moveTo(x, apexY);
    c.lineTo(x - halfW, bottomY);
    c.lineTo(x - halfW * 0.35f, bottomY);
    c.lineTo(x - halfW * 0.06f, apexY + h * 0.06f);
    c.closePath();
    c.fill(snow(0.5f), true);
  }
}

// A wooden supply crate with plank framing, an X brace and a snow cap.
void drawCrate(Painter& c, float x, float baseY, float size, float tilt) {
  c.save();
  c.translate(x, baseY);
  c.rotate(tilt);
  c.fillRect(-size / 2, -size, size, size, CRATE_WOOD);
  // darker lower planks for a bit of form
  c.fillRect(-size / 2, -size * 0.3f, size, size * 0.3f, CRATE_DARK);
  const float lw = std::max(1.5f, size * 0.055f);
  c.strokeRect(-size / 2, -size, size, size, CRATE_LINE, lw);
  // frame rails
  c.beginPath();
  c.moveTo(-size / 2, -size * 0.78f);
  c.lineTo(size / 2, -size * 0.78f);
  c.moveTo(-size / 2, -size * 0.22f);
  c.lineTo(size / 2, -size * 0.22f);
  c.stroke(CRATE_LINE, lw);
  // X brace
  c.beginPath();
  c.moveTo(-size / 2, -size * 0.78f);
  c.lineTo(size / 2, -size * 0.22f);
  c.moveTo(size / 2, -size * 0.78f);
  c.lineTo(-size / 2, -size * 0.22f);
  c.stroke(CRATE_LINE, lw);
  // snow piled on the lid, sagging over the windward edge
  c.beginPath();
  c.moveTo(-size / 2 - size * 0.06f, -size);
  c.quadraticCurveTo(0, -size - size * 0.16f, size / 2 + size * 0.04f, -size);
  c.lineTo(size / 2 + size * 0.04f, -size * 0.92f);
  c.lineTo(-size / 2 - size * 0.06f, -size * 0.88f);
  c.closePath();
  c.fill(snow(0.85f));
  c.restore();
}

void drawSnowman(Painter& c, float x, float baseY, float s) {
  const ImU32 body = snow(0.95f);
  const ImU32 shade = rgbaf(170, 192, 224, 0.9f);
  // three stacked balls, biggest at the bottom
  const std::pair<float, float> balls[] = {
      {baseY - s * 0.34f, s * 0.36f}, {baseY - s * 0.86f, s * 0.26f}, {baseY - s * 1.26f, s * 0.19f}};
  // stick arms behind the body
  c.beginPath();
  c.moveTo(x - s * 0.2f, baseY - s * 0.92f);
  c.lineTo(x - s * 0.58f, baseY - s * 1.12f);
  c.moveTo(x - s * 0.5f, baseY - s * 1.06f);
  c.lineTo(x - s * 0.6f, baseY - s * 1.26f);
  c.moveTo(x + s * 0.2f, baseY - s * 0.9f);
  c.lineTo(x + s * 0.56f, baseY - s * 0.72f);
  c.stroke(css("#4a3421"), std::max(1.6f, s * 0.035f), LineCap::Round);

  for (const auto& [cy, r] : balls) {
    c.fillCircle(x, cy, r, body);
    c.beginPath();
    c.arc(x + r * 0.34f, cy + r * 0.1f, r * 0.62f, -kPi * 0.35f, kPi * 0.5f);
    c.fill(shade);
  }
  // coal eyes + buttons. The TS adds all four arcs to ONE path without moveTo,
  // so canvas joins them with straight lines and the fill also covers the
  // quadrilateral between the arcs' start points (a thin dark wedge from the
  // eyes down to the buttons). Drawn here as the circles plus that wedge.
  const ImU32 coal = css("#1b1b22");
  const float er = s * 0.026f, br = s * 0.028f;
  c.fillCircle(x - s * 0.07f, baseY - s * 1.3f, er, coal);
  c.fillCircle(x + s * 0.06f, baseY - s * 1.3f, er, coal);
  c.fillCircle(x, baseY - s * 0.92f, br, coal);
  c.fillCircle(x, baseY - s * 0.8f, br, coal);
  c.beginPath();
  c.moveTo(x - s * 0.07f + er, baseY - s * 1.3f);
  c.lineTo(x + s * 0.06f + er, baseY - s * 1.3f);
  c.lineTo(x + br, baseY - s * 0.92f);
  c.lineTo(x + br, baseY - s * 0.8f);
  c.closePath();
  c.fill(coal, true);
  // carrot nose
  c.beginPath();
  c.moveTo(x, baseY - s * 1.26f);
  c.lineTo(x + s * 0.17f, baseY - s * 1.22f);
  c.lineTo(x + s * 0.01f, baseY - s * 1.19f);
  c.closePath();
  c.fill(css("#e2802f"));
  // scarf + hat
  const ImU32 scarf = css("#b8354a");
  c.fillRect(x - s * 0.2f, baseY - s * 1.11f, s * 0.4f, s * 0.07f, scarf);
  c.fillRect(x + s * 0.06f, baseY - s * 1.1f, s * 0.09f, s * 0.22f, scarf);
  const ImU32 hat = css("#242430");
  c.fillRect(x - s * 0.26f, baseY - s * 1.44f, s * 0.52f, s * 0.05f, hat);
  c.fillRect(x - s * 0.16f, baseY - s * 1.66f, s * 0.32f, s * 0.24f, hat);
}

void drawScene(Painter& c, float width, float height) {
  SeededRng rng(0x51e6a1);
  const float horizon = height * 0.8f;

  // --- far range: pale and hazy, reading as distance ---
  // ONE continuous ridge rather than a row of separate triangles: at this alpha,
  // overlapping triangles would double up and show as glassy shards.
  const float farBase = horizon - height * 0.02f;
  const float farStep = width * 0.13f;
  std::vector<std::pair<float, float>> peaks;
  c.beginPath();
  c.moveTo(-width * 0.14f, farBase);
  for (float x = -width * 0.14f; x < width * 1.16f; x += farStep) {
    const float apexY = farBase - height * (0.08f + rng.f() * 0.1f);
    peaks.emplace_back(x, apexY);
    c.lineTo(x, apexY);
    // valley between this peak and the next
    c.lineTo(x + farStep * 0.5f, farBase - height * (0.015f + rng.f() * 0.03f));
  }
  c.lineTo(width * 1.16f, farBase);
  c.closePath();
  c.fill(FAR_ROCK, true);
  // pale caps on the taller far peaks only
  for (const auto& [px, py] : peaks) {
    if (farBase - py < height * 0.12f) continue;
    const float capH = (farBase - py) * 0.22f;
    c.beginPath();
    c.moveTo(px, py);
    c.lineTo(px + capH * 0.7f, py + capH);
    c.lineTo(px - capH * 0.7f, py + capH);
    c.closePath();
    c.fill(FAR_CAP);
  }

  // Reskin: atmospheric depth, baked with the valley. A cold glow in the sky
  // behind the far range, and a haze bank between the two ranges.
  {
    const ImVec2 o = c.transform().apply(ImVec2(0, 0));
    glowEllipse(c.dl, ImVec2(o.x + width * 0.62f, o.y + farBase - height * 0.18f), width * 0.45f, height * 0.28f,
                rgbaf(170, 196, 236, 0.16f));
    vband(c.dl, o.x, o.y + farBase - height * 0.12f, o.x + width, o.y + farBase + height * 0.02f, rgbaf(150, 176, 214, 0),
          rgbaf(150, 176, 214, 0.22f));
  }

  // --- near range: dark rock with bright caps ---
  const float nearBase = horizon + height * 0.05f;
  for (float x = -width * 0.14f; x < width * 1.14f; x += width * 0.24f) {
    const float halfW = width * (0.15f + rng.f() * 0.1f);
    const float apexY = nearBase - height * (0.22f + rng.f() * 0.2f);
    drawMountain(c, rng, x, nearBase, halfW, apexY, NEAR_ROCK, NEAR_SHADE, NEAR_CAP);
  }

  // mist settling at the foot of the near range
  {
    const ImVec2 o = c.transform().apply(ImVec2(0, 0));
    vband(c.dl, o.x, o.y + nearBase - height * 0.1f, o.x + width, o.y + nearBase, rgbaf(170, 192, 226, 0),
          rgbaf(170, 192, 226, 0.26f));
  }

  // --- the snowfield the foreground props stand on ---
  const float fieldTop = horizon + height * 0.035f;
  const GradientStop2 field[] = {{0, snow(0.2f)}, {0.5f, snow(0.4f)}, {1, snow(0.52f)}};
  c.beginPath();
  c.moveTo(0, height);
  c.lineTo(0, fieldTop + 10);
  // a gently undulating snowline rather than a ruled edge
  for (float x = 0; x <= width; x += std::max(40.0f, width / 18))
    c.lineTo(x, fieldTop + std::sin(x * 0.012f) * 8 + std::cos(x * 0.031f) * 5);
  c.lineTo(width, height);
  c.closePath();
  c.fillLinear(0, fieldTop, 0, height, field, true);

  // --- pines standing on the field ---
  const float pineBase = height * 0.9f;
  const int pineCount = std::max(4, static_cast<int>(std::round(width / 210)));
  for (int i = 0; i < pineCount; i++) {
    const float px = (width / pineCount) * (i + 0.5f) + (rng.f() - 0.5f) * (width / pineCount) * 0.8f;
    const float ph = height * (0.1f + rng.f() * 0.1f);
    const float pb = pineBase + rng.f() * height * 0.02f;
    drawPine(c, rng, px, pb, ph);
  }

  // --- wind-sculpted snow hummocks in front of the pines ---
  for (int i = 0; i < 7; i++) {
    const float mx = rng.f() * width;
    const float mw = width * (0.06f + rng.f() * 0.1f);
    const float mh = height * (0.014f + rng.f() * 0.022f);
    const float my = height * (0.9f + rng.f() * 0.05f);
    c.beginPath();
    c.ellipse(mx, my, mw, mh, 0, kPi, kPi * 2);
    c.closePath();
    c.fill(snow(0.34f));
  }

  // --- foreground props: a crate stack, a lone crate, a snowman ---
  const float propBase = height * 0.955f;
  const float crate = std::max(30.0f, std::min(58.0f, width * 0.042f));
  const float stackX = width * 0.17f;
  drawCrate(c, stackX, propBase, crate, 0);
  drawCrate(c, stackX + crate * 0.92f, propBase, crate * 0.82f, 0.04f);
  drawCrate(c, stackX + crate * 0.34f, propBase - crate, crate * 0.7f, -0.07f);

  drawCrate(c, width * 0.78f, propBase + crate * 0.1f, crate * 0.9f, 0.06f);
  drawCrate(c, width * 0.86f, propBase + crate * 0.14f, crate * 0.62f, -0.12f);

  drawSnowman(c, width * 0.53f, propBase - crate * 0.05f, crate * 1.5f);
}

void build(float width, float height) {
  g.width = width;
  g.height = height;
  const int count = std::max(140, std::min(420, static_cast<int>(std::round((width * height) / 3200))));
  g.flakes.clear();
  for (int i = 0; i < count; ++i) g.flakes.push_back(makeFlake(true));
  // seed the drift with gentle random bumps; grows toward driftMax over time
  const int cols = std::max(12, static_cast<int>(std::round(width / 60)));
  g.driftMax = std::min(70.0f, height * 0.09f);
  g.drift.clear();
  for (int i = 0; i <= cols; ++i) g.drift.push_back(rnd(6, 16));
}

void simulateFrame(float dt) {
  g.simTime += dt;
  const float elapsed = static_cast<float>(g.simTime);
  // pick a fresh gust target every so often, then ease toward it
  g.gustCountdown -= dt;
  if (g.gustCountdown <= 0) {
    g.gustTarget = rnd(-2, GUST_MAX);
    g.gustCountdown = rnd(0.4f, 2.2f);
  }
  g.gust += (g.gustTarget - g.gust) * GUST_EASE;
  const float wind = BASE_WIND + std::sin(elapsed * 0.6f) * WIND_SWAY + g.gust;
  g.gustNorm = std::max(0.0f, std::min(1.0f, g.gust / GUST_MAX));

  for (Flake& p : g.flakes) {
    const float fall = FALL_MIN + p.depth * FALL_SPAN;
    p.wobblePhase += dt * p.wobbleSpeed;
    const float wobble = std::sin(p.wobblePhase) * 26 * p.depth;
    const float push = wind * (35 + p.depth * 95);
    const float vx = push + wobble;
    p.x += vx * dt;
    p.y += fall * dt;
    // wrap around: exit right/bottom, re-enter left/top
    if (p.y > g.height + 12) {
      p.y = rnd(-40, -10);
      p.x = rnd(-40, g.width);
    }
    if (p.x > g.width + 20) p.x = -20;
    else if (p.x < -40) p.x = g.width + 10;
    p.vx = vx;
    p.fall = fall;
  }
  // slowly accumulate toward the cap
  for (float& d : g.drift)
    if (d < g.driftMax) d += dt * rnd(0.5f, 1.6f);
}

void drawDrift(Painter& c, float elapsed) {
  if (g.drift.size() < 2) return;
  const float step = g.width / (g.drift.size() - 1);
  c.beginPath();
  c.moveTo(0, g.height);
  for (size_t i = 0; i < g.drift.size(); i++) {
    // a lazy sway on the surface
    const float sway = std::sin(elapsed * 0.6f + i * 0.7f) * 3;
    const float x = i * step;
    const float y = g.height - g.drift[i] - sway;
    if (i == 0) c.lineTo(x, y);
    else {
      // smooth the crest between bumps
      const float px = (i - 1) * step;
      c.quadraticCurveTo((px + x) / 2, y, x, y);
    }
  }
  c.lineTo(g.width, g.height);
  c.closePath();
  const GradientStop2 stops[] = {{0, snow(0.52f)}, {1, snow(0.72f)}};
  c.fillLinear(0, g.height - g.driftMax, 0, g.height, stops, true);
}

void drawBlizzard(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted) g = State{};
  if (f.restarted || width != g.width || height != g.height) build(width, height);

  const int steps = g.step.advance(f.dt);
  for (int i = 0; i < steps; ++i) simulateFrame(g.step.step);

  Painter c(f.dl, f.min);
  // The valley sits behind the storm, dimmed slightly so page content in front
  // of the overlay stays readable.
  g.valley.draw(f.dl, f.min, width, height, [&] {
    c.globalAlpha = 0.82f;
    drawScene(c, width, height);
    c.globalAlpha = 1;
  });

  // Haze that thickens during the strongest gusts, heavier near the ground
  // (blowing snow hugs the field).
  const float haze = 0.008f + g.gustNorm * 0.03f;
  vband(f.dl, f.min.x, f.min.y, f.max.x, f.max.y, snow(haze * 0.4f), snow(haze * 2.2f));

  // Far flakes are soft dots (one quad each); nearer ones keep the motion streak.
  for (const Flake& p : g.flakes) {
    const float alpha = 0.18f + p.depth * 0.34f;
    if (p.depth < 0.3f) {
      scene::dot(f.dl, ImVec2(f.min.x + p.x, f.min.y + p.y), 0.5f + p.depth * 1.6f, snow(alpha), 0.6f);
      continue;
    }
    c.strokeLine(p.x, p.y, p.x - p.vx * STREAK, p.y - p.fall * STREAK, snow(alpha), 0.6f + p.depth * 2, LineCap::Round);
  }

  drawDrift(c, static_cast<float>(f.time));
}

SHIBA_THEME_SCENE("blizzard", drawBlizzard);

}  // namespace
}  // namespace shiba::ui
