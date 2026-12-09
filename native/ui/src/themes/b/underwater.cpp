// theme/themes/underwater.tsx: a reef under swaying sunbeams. Little fish
// wander, flee the cursor and bolt from a cruising shark; corals sway on the
// sandy bed and bubbles rise. Every click puffs out a cluster of bubbles.
//
// The TypeScript advances the fish, shark and bubbles once per animation frame;
// here that runs as fixed 60 Hz steps.
#include <algorithm>
#include <cmath>
#include <vector>

#include "canvas.hpp"
#include "themes/common/baked_layer.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

// --- Scene tuning ------------------------------------------------------------
constexpr float FLOOR_HEIGHT = 70;  // sandy reef bed band
constexpr float CORAL_SWAY = 6;     // px of tip sway at the peak of the sine
constexpr float FLEE_RADIUS = 150;  // cursor scare distance for the little fish
constexpr float SHARK_SCARE = 220;  // fish bolt when the shark gets this close
constexpr float EDGE_MARGIN = 70;
constexpr float EDGE_FORCE = 0.16f;
constexpr float DAMPING = 0.95f;
constexpr float CRUISE_SPEED = 1.6f;
constexpr float FLEE_SPEED = 5;

struct FishColors {
  ImU32 body, fin;
};
const FishColors FISH_PALETTE[] = {
    {hex("#ff9f43"), hex("#ff7a1a")},  // clownfish orange
    {hex("#ffd24a"), hex("#f5b400")},  // yellow tang
    {hex("#ff6b8b"), hex("#ff3d6a")},  // coral pink
    {hex("#5ad1c4"), hex("#2bb3a4")},  // teal
    {hex("#7aa8ff"), hex("#4c7dff")},  // electric blue
    {hex("#c58bff"), hex("#a25cff")},  // violet
};
const ImU32 CORAL_PALETTE[] = {hex("#ff6f91"), hex("#ff9671"), hex("#c780ff"), hex("#ff8fab"), hex("#ffb26b")};

struct Fish {
  float x, y, vx, vy, size, maxSpeed;
  ImU32 body, fin;
  float wander, wigglePhase, fleeing;
};
struct Bubble {
  float x, y, r, speed, wobble, phase;
};
struct Coral {
  float x, height;
  ImU32 color;
  float spread, phase;
  int branches;
};
struct Shark {
  float x, y, baseY;
  float dir;  // +1 swimming right, -1 swimming left
  float speed, size, bob;
};

struct Underwater {
  SceneLife life;
  ImVec2 lastMouse{-9999, -9999};
  FixedStep stepper;
  Canvas ctx;
  float width = 0, height = 0, floorY = 0;
  std::vector<Fish> fish;
  std::vector<Bubble> bubbles;
  std::vector<Coral> corals;
  MorphLayer coralMorph;
  scene::BakedLayer farReef;  // reskin: distant reef silhouettes, baked per size
  Shark shark{};
  ImVec2 mouse{-9999, -9999};
  double simTime = 0;

  Fish spawnFish() {
    const float size = rnd(9, 18);
    const FishColors& c = FISH_PALETTE[static_cast<int>(rnd() * 6)];
    return Fish{rnd(0, width), rnd(height * 0.12f, floorY - 24), rnd(-1, 1) * CRUISE_SPEED, rnd(-0.4f, 0.4f), size,
                CRUISE_SPEED * rnd(0.75f, 1.25f), c.body, c.fin, rnd(0, kTau), rnd(0, kTau), 0};
  }
  static Bubble spawnBubble(float x, float y) { return Bubble{x, y, rnd(1.5f, 5), rnd(0.4f, 1.3f), rnd(6, 18), rnd(0, kTau)}; }
  Shark spawnShark() {
    const float dir = rnd() > 0.5f ? 1.0f : -1.0f;
    const float y = rnd(height * 0.2f, height * 0.5f);
    return Shark{dir > 0 ? -160 : width + 160, y, y, dir, rnd(0.9f, 1.4f), rnd(46, 60), rnd(0, kTau)};
  }

  void build(float w, float h) {
    width = w;
    height = h;
    floorY = height - FLOOR_HEIGHT;
    const int fishCount = std::max(6, std::min(16, static_cast<int>(std::round(width / 130))));
    fish.clear();
    for (int i = 0; i < fishCount; ++i) fish.push_back(spawnFish());
    const int bubbleCount = std::max(10, std::min(36, static_cast<int>(std::round(width / 60))));
    bubbles.clear();
    for (int i = 0; i < bubbleCount; ++i) bubbles.push_back(spawnBubble(rnd(0, width), rnd(0, height)));
    const int coralCount = std::max(5, std::min(14, static_cast<int>(std::round(width / 150))));
    corals.clear();
    coralMorph.invalidate();
    for (int i = 0; i < coralCount; ++i)
      corals.push_back({rnd(24, width - 24), rnd(46, 120), CORAL_PALETTE[static_cast<int>(rnd() * 5)], rnd(0.5f, 1),
                        rnd(0, kTau), 2 + static_cast<int>(rnd() * 3)});
    shark = spawnShark();
  }

  // --- rendering helpers ---------------------------------------------------
  // Sunlight beams fanning down from the surface ('lighter' compositing in the
  // canvas; plain alpha blending here).
  void drawRays(float elapsed) {
    // Reskin: soft-edged shafts (bright core, transparent edges) instead of
    // hard trapezoids; each breathes slowly.
    const int rays = 5;
    ImDrawList* dl = ctx.drawList();
    const ImVec2 o = ctx.matrix().apply(0, 0);
    for (int i = 0; i < rays; ++i) {
      const float sway = std::sin(elapsed * 0.22f + i * 1.3f) * 50;
      const float topX = (i + 0.5f) / rays * width + sway;
      const float pulse = 0.75f + 0.25f * std::sin(elapsed * 0.35f + i * 2.3f);
      scene::lightShaft(dl, ImVec2(o.x + topX, o.y), 40.0f + 14 * (i % 2), ImVec2(o.x + topX + 80, o.y + height * 0.95f),
                        120.0f + 30 * (i % 3), rgbaf(200, 240, 255, 0.2f * pulse), 0.05f);
    }
  }

  // Distant reef: two rows of rounded rock and coral silhouettes, bluer with
  // distance (aerial perspective under water).
  void drawFarReef(scene::Painter& p) {
    scene::SeededRng rng(0x5EAu);
    for (int layer = 0; layer < 2; ++layer) {
      const ImU32 col = layer == 0 ? rgbaf(30, 96, 130, 0.28f) : rgbaf(18, 70, 102, 0.4f);
      const float base = floorY + 6 - (layer == 0 ? 24 : 0);
      float x = -40;
      while (x < width + 40) {
        const float w = 70 + rng.f() * 140, h = (layer == 0 ? 60 : 30) + rng.f() * (layer == 0 ? 80 : 40);
        p.fillEllipse(x + w * 0.5f, base, w * 0.6f, h, 0, col);
        // a fan coral or two on the far ridge
        if (layer == 0 && rng.f() < 0.5f) {
          const float fx = x + w * 0.5f, fy = base - h * 0.8f;
          for (int k = -2; k <= 2; ++k)
            p.strokeLine(fx, fy + 30, fx + k * 14, fy - 20 - std::abs(k) * -4.0f, rgbaf(40, 110, 140, 0.25f), 3, scene::LineCap::Round);
        }
        x += w * 0.7f;
      }
    }
  }

  // Darken toward the deep — a vertical shadow that grows toward the floor.
  void drawDepth() {
    ctx.fillRectLinear(0, 0, width, height, ImVec2(0, 0), ImVec2(0, height),
                       {{0, rgbaf(2, 20, 46, 0)}, {0.55f, rgbaf(2, 18, 44, 0.18f)}, {1, rgbaf(1, 10, 28, 0.62f)}});
  }

  void drawFloor() {
    ctx.fillRectLinear(0, floorY - 24, width, height - floorY + 24, ImVec2(0, floorY - 24), ImVec2(0, height),
                       {{0, rgbaf(38, 60, 84, 0)}, {0.4f, rgbaf(30, 48, 70, 0.5f)}, {1, rgbaf(16, 28, 46, 0.9f)}});
  }

  // A branching coral: a trunk that splits into a few swaying arms.
  void drawBranch(Canvas& ctx, const Coral& c, float x, float y, float angle, float len, float wsw, float w) {
    if (len < 8 || w < 1) return;
    const float ex = x + std::cos(angle) * len + wsw;
    const float ey = y - std::sin(angle) * len;
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(ex, ey);
    // Butt ends: the knob below covers this end and the parent's knob the
    // other, so caps would only double-blend under the 0.9 alpha.
    ctx.stroke(c.color, w);
    // rounded knob tip
    ctx.fillCircle(ex, ey, w * 0.6f, c.color);
    const float spreadAng = 0.5f * c.spread;
    drawBranch(ctx, c, ex, ey, angle + spreadAng, len * 0.7f, wsw * 0.7f, w * 0.7f);
    drawBranch(ctx, c, ex, ey, angle - spreadAng, len * 0.7f, wsw * 0.7f, w * 0.7f);
  }

  // sway = sin(elapsed * 0.8 + phase) * 6, as in the TypeScript.
  void drawCoral(Canvas& ctx, const Coral& c, float sway) {
    ctx.save();
    ctx.globalAlpha = 0.9f;
    for (int b = 0; b < c.branches; ++b) {
      const float baseAngle = kPi / 2 + (b - (c.branches - 1) / 2.0f) * 0.35f;
      drawBranch(ctx, c, c.x, height, baseAngle, c.height * 0.5f, sway, std::max(4.0f, c.height * 0.09f));
    }
    ctx.restore();
  }

  void tri(float x0, float y0, float x1, float y1, float x2, float y2, ImU32 col) {
    ctx.beginPath();
    ctx.moveTo(x0, y0);
    ctx.lineTo(x1, y1);
    ctx.lineTo(x2, y2);
    ctx.closePath();
    ctx.fill(col);
  }

  void drawFish(const Fish& fIn) {
    // Depth: smaller fish are further away, so more water tints them.
    Fish f = fIn;
    const float haze = (1.0f - std::clamp((f.size - 9.0f) / 9.0f, 0.0f, 1.0f)) * 0.4f;
    const ImU32 water = IM_COL32(16, 92, 130, 255);
    f.body = ui::mix(water, f.body, haze);
    f.fin = ui::mix(water, f.fin, haze);
    const float s = f.size;
    const float angle = std::atan2(f.vy, f.vx);
    ctx.save();
    ctx.translate(f.x, f.y);
    ctx.rotate(angle);
    if (std::fabs(angle) > kPi / 2) ctx.scale(1, -1);  // keep belly down when facing left
    const float wag = std::sin(f.wigglePhase) * 0.45f;
    // tail
    tri(-s * 0.75f, 0, -s * 1.5f, -s * 0.55f + wag * s, -s * 1.5f, s * 0.55f + wag * s, f.fin);
    // dorsal fin
    tri(-s * 0.1f, -s * 0.45f, -s * 0.5f, -s * 0.95f, s * 0.25f, -s * 0.4f, f.fin);
    // body, with a soft light from above
    ctx.beginPath();
    ctx.ellipse(0, 0, s, s * 0.58f, 0, 0, kTau);
    ctx.fill(f.body);
    ctx.beginPath();
    ctx.ellipse(s * 0.08f, -s * 0.2f, s * 0.66f, s * 0.22f, 0, 0, kTau);
    ctx.fill(rgbaf(255, 255, 255, 0.15f));
    // eye
    ctx.fillCircle(s * 0.55f, -s * 0.12f, s * 0.16f, IM_COL32_WHITE);
    ctx.fillCircle(s * 0.6f, -s * 0.12f, s * 0.08f, hex("#20303a"));
    ctx.restore();
  }

  void drawShark(const Shark& sh) {
    const float s = sh.size;
    ctx.save();
    ctx.translate(sh.x, sh.y);
    ctx.scale(sh.dir, 1);  // face travel direction
    const float wag = std::sin(sh.bob) * 0.25f;
    const ImU32 fin = hex("#5c6b78");
    // tail
    ctx.beginPath();
    ctx.moveTo(-s * 1.05f, 0);
    ctx.lineTo(-s * 1.55f, -s * 0.55f + wag * s);
    ctx.lineTo(-s * 1.4f, 0);
    ctx.lineTo(-s * 1.55f, s * 0.5f + wag * s);
    ctx.closePath();
    ctx.fill(fin);
    // dorsal fin
    tri(-s * 0.1f, -s * 0.38f, -s * 0.45f, -s * 0.9f, s * 0.25f, -s * 0.34f, fin);
    // pectoral fin
    tri(s * 0.1f, s * 0.25f, -s * 0.2f, s * 0.75f, s * 0.35f, s * 0.28f, fin);
    // body
    ctx.beginPath();
    ctx.moveTo(s * 1.15f, 0);  // snout
    ctx.quadTo(s * 0.4f, -s * 0.5f, -s * 0.9f, -s * 0.16f);
    ctx.quadTo(-s * 1.0f, 0, -s * 0.9f, s * 0.16f);
    ctx.quadTo(s * 0.4f, s * 0.5f, s * 1.15f, 0);
    ctx.closePath();
    ctx.fill(hex("#6b7a86"));
    // pale belly
    ctx.beginPath();
    ctx.moveTo(s * 1.0f, s * 0.06f);
    ctx.quadTo(s * 0.3f, s * 0.42f, -s * 0.8f, s * 0.13f);
    ctx.quadTo(s * 0.3f, s * 0.24f, s * 1.0f, s * 0.06f);
    ctx.closePath();
    ctx.fill(rgbaf(200, 214, 224, 0.55f));
    // gills
    for (int g = 0; g < 3; ++g) {
      ctx.beginPath();
      ctx.moveTo(s * (0.5f - g * 0.1f), -s * 0.18f);
      ctx.lineTo(s * (0.5f - g * 0.1f), s * 0.18f);
      ctx.stroke(rgbaf(40, 55, 66, 0.5f), 1.4f);
    }
    // eye
    ctx.fillCircle(s * 0.78f, -s * 0.1f, s * 0.07f, hex("#12202b"));
    ctx.restore();
  }

  void drawBubble(const Bubble& b) {
    // Sprite fill + one AA ring + sprite glint.
    ImDrawList* dl = ctx.drawList();
    const ImVec2 p = ctx.matrix().apply(b.x, b.y);
    scene::dot(dl, p, b.r, rgbaf(255, 255, 255, 0.10f));
    dl->AddCircle(p, b.r, rgbaf(255, 255, 255, 0.42f), b.r < 3 ? 10 : 14, 1.0f);
    scene::dot(dl, ImVec2(p.x - b.r * 0.3f, p.y - b.r * 0.3f), b.r * 0.3f, rgbaf(255, 255, 255, 0.6f));
  }

  // --- simulation ----------------------------------------------------------
  void updateFish(Fish& f, float dt) {
    float fx = 0, fy = 0;
    // flee the cursor
    const float dx = f.x - mouse.x, dy = f.y - mouse.y;
    const float md = std::hypot(dx, dy);
    if (md < FLEE_RADIUS && md > 0.01f) {
      const float strength = 1 - md / FLEE_RADIUS;
      f.fleeing = std::max(f.fleeing, strength);
      fx += dx / md * strength;
      fy += dy / md * strength;
    }
    // flee the shark, harder
    const float sdx = f.x - shark.x, sdy = f.y - shark.y;
    const float sd = std::hypot(sdx, sdy);
    if (sd < SHARK_SCARE && sd > 0.01f) {
      const float strength = 1 - sd / SHARK_SCARE;
      f.fleeing = std::max(f.fleeing, strength);
      fx += sdx / sd * strength * 1.6f;
      fy += sdy / sd * strength * 1.6f;
    }
    if (fx == 0 && fy == 0) {
      f.fleeing = std::max(0.0f, f.fleeing - dt * 2);
      // idle wander
      f.wander += rnd(-0.5f, 0.5f);
      fx += std::cos(f.wander) * 0.06f;
      fy += std::sin(f.wander) * 0.036f;
    }
    // stay inside the reef
    if (f.x < EDGE_MARGIN) fx += EDGE_FORCE * (1 - f.x / EDGE_MARGIN);
    if (f.x > width - EDGE_MARGIN) fx -= EDGE_FORCE * (1 - (width - f.x) / EDGE_MARGIN);
    if (f.y < EDGE_MARGIN) fy += EDGE_FORCE * (1 - f.y / EDGE_MARGIN);
    if (f.y > floorY - 12) fy -= EDGE_FORCE * 1.5f;

    f.vx = (f.vx + fx) * DAMPING;
    f.vy = (f.vy + fy) * DAMPING;
    const float max = f.fleeing > 0.05f ? FLEE_SPEED : f.maxSpeed;
    const float sp = std::hypot(f.vx, f.vy);
    if (sp > max) {
      f.vx = f.vx / sp * max;
      f.vy = f.vy / sp * max;
    }
    f.x = std::max(-30.0f, std::min(width + 30, f.x + f.vx));
    f.y = std::max(6.0f, std::min(floorY - 4, f.y + f.vy));
    f.wigglePhase += 0.2f + sp * 0.14f;
  }

  void updateShark(float elapsed) {
    Shark& sh = shark;
    sh.bob += 0.05f;
    sh.x += sh.dir * sh.speed;
    sh.y = sh.baseY + std::sin(elapsed * 0.6f + sh.bob) * 14;
    // once fully off-screen, loop back in from the other side at a new depth
    if ((sh.dir > 0 && sh.x > width + 180) || (sh.dir < 0 && sh.x < -180)) {
      sh.dir = rnd() > 0.5f ? 1.0f : -1.0f;
      sh.baseY = rnd(height * 0.2f, height * 0.5f);
      sh.y = sh.baseY;
      sh.x = sh.dir > 0 ? -180 : width + 180;
      sh.speed = rnd(0.9f, 1.4f);
    }
  }

  void updateBubble(Bubble& b) {
    b.phase += 0.04f;
    b.y -= b.speed;
    b.x += std::sin(b.phase) * (b.wobble * 0.02f);
    if (b.y < -b.r) {
      b.x = rnd(0, width);
      b.y = height + b.r;
      b.r = rnd(1.5f, 5);
      b.speed = rnd(0.4f, 1.3f);
    }
  }

  void tick(const SceneFrame& f) {
    if (life.needsBuild(f)) {
      build(f.max.x - f.min.x, f.max.y - f.min.y);
      simTime = f.time;
    }
    // --- input: mousemove / leaving the window / click bursts ---
    const Pointer ptr = readPointer(f, lastMouse);
    mouse = ptr.valid ? ptr.pos : ImVec2(-9999, -9999);
    if (ptr.down) {
      const int burst = 6 + static_cast<int>(rnd() * 5);
      for (int i = 0; i < burst && bubbles.size() < 120; ++i)
        bubbles.push_back(spawnBubble(ptr.pos.x + rnd(-14, 14), ptr.pos.y + rnd(-10, 10)));
    }

    const int n = stepper.steps(f.dt);
    for (int s = 0; s < n; ++s) {
      simTime += 1.0 / 60.0;
      updateShark(static_cast<float>(simTime));
      for (Fish& fi : fish) updateFish(fi, 1.0f / 60.0f);
      for (Bubble& b : bubbles) updateBubble(b);
    }

    const float elapsed = static_cast<float>(f.time);
    ctx.begin(f.dl, f.min);
    drawRays(elapsed);
    // marine snow: tiny motes drifting down slowly, far behind everything
    for (int i = 0; i < 28; ++i) {
      const float k = std::fmod(i * 0.618034f, 1.0f), j = std::fmod(i * 0.754877f, 1.0f);
      float y = std::fmod(j * (height + 40) + elapsed * (5 + 6 * k), height + 40) - 20;
      const float x = k * width + std::sin(elapsed * 0.3f + i) * 12;
      scene::dot(f.dl, ImVec2(f.min.x + x, f.min.y + y), 0.8f + 1.2f * j, rgbaf(210, 240, 255, 0.18f + 0.14f * k), 0.6f);
    }
    farReef.draw(f.dl, f.min, f.max.x - f.min.x, f.max.y - f.min.y, 1.0f, [&](scene::Painter& p) { drawFarReef(p); });
    drawDepth();
    drawFloor();
    // Every coral joint moves linearly with its sway, so the corals are
    // recorded at rest and at full sway and blended per frame.
    if (!coralMorph.valid()) {
      for (int pass = 0; pass < 2; ++pass) {
        Canvas& rc = coralMorph.beginPass(pass);
        for (const Coral& c : corals) {
          drawCoral(rc, c, pass * CORAL_SWAY);
          coralMorph.endGroup();
        }
        coralMorph.endPass();
      }
    }
    if (coralMorph.valid()) {
      const Mat2D toScreen{1, 0, 0, 1, f.min.x, f.min.y};
      for (size_t i = 0; i < corals.size(); ++i)
        coralMorph.blitGroup(f.dl, i, toScreen, std::sin(elapsed * 0.8f + corals[i].phase));
    } else {
      for (const Coral& c : corals) drawCoral(ctx, c, std::sin(elapsed * 0.8f + c.phase) * CORAL_SWAY);
    }
    drawShark(shark);
    for (const Fish& fi : fish) drawFish(fi);
    for (int i = static_cast<int>(bubbles.size()) - 1; i >= 0; --i) drawBubble(bubbles[i]);
  }
};

void drawUnderwater(const SceneFrame& f) {
  static Underwater scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("underwater", shiba::ui::themes_b::drawUnderwater);
