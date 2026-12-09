// theme/themes/sakura.tsx: a single large cherry blossom tree drawn
// procedurally — a recursive, tapering branch structure topped with fluffy
// blossom clusters, over a soft dawn glow, with petals drifting off the canopy
// on a gentle wind.
//
// As in the TypeScript, the tree is grown once (deterministic PRNG, hard cap on
// blossom clusters) into two cached layers — branches and canopy — which are
// replayed every frame through a shear anchored at the ground, the canopy
// leaning a little further than the trunk so it rustles against the branches.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::themes_b {
namespace {

const ImU32 TRUNK_COLORS[] = {hex("#7a5443"), hex("#6b4436"), hex("#5c3a2e")};
// Layered from pale to deep so the canopy reads as soft, sunlit blossom masses
// rather than flat pink blobs.
const ImU32 BLOSSOM_COLORS[] = {hex("#ffe3ef"), hex("#ffc8de"), hex("#f9a8ca"), hex("#f386b0")};
const ImU32 PETAL_COLORS[] = {hex("#ffd0e2"), hex("#ffbcd6"), hex("#f9a8ca")};

// Hard ceiling on canopy detail: a few hundred clusters is visually equivalent
// at this scale and builds in a couple of milliseconds.
constexpr size_t MAX_BLOSSOMS = 300;
// How far the trunk / canopy lean per pixel of height, at full gust.
constexpr float TRUNK_SWAY = 0.011f;
constexpr float CANOPY_SWAY = 0.024f;
// The whole tree sits behind UI content as an atmospheric backdrop.
constexpr float TREE_ALPHA = 0.68f;

// Small deterministic PRNG (mulberry32) so the tree's shape is identical on
// every build — resizing shouldn't grow a whole new tree.
struct Mulberry {
  uint32_t s;
  explicit Mulberry(uint32_t seed) : s(seed) {}
  float operator()() {
    s += 0x6d2b79f5u;
    uint32_t t = s;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return static_cast<float>((t ^ (t >> 14))) / 4294967296.0f;
  }
};
float rr(Mulberry& rng, float lo, float hi) { return lo + rng() * (hi - lo); }

struct BlossomPoint {
  float x, y, r;
};
struct Petal {
  float x, y, size, rot, spin, fall, sway, swayPhase;
  ImU32 color;
};

void drawPetalShape(Canvas& c, float s, ImU32 col) {
  // A single rounded blossom petal with a soft notch at the wide end.
  c.beginPath();
  c.moveTo(0, -s);
  c.bezierTo(s * 0.9f, -s * 0.6f, s * 0.7f, s * 0.6f, 0, s);
  c.bezierTo(-s * 0.7f, s * 0.6f, -s * 0.9f, -s * 0.6f, 0, -s);
  c.closePath();
  c.fill(col);
}

struct Sakura {
  SceneLife life;
  Canvas ctx;
  Layer branchLayer, canopyLayer;
  float width = 0, height = 0;
  struct {
    float x, y, w, h;
  } canopy{0, 0, 1, 1};
  std::vector<Petal> petals;
  std::vector<BlossomPoint> blossoms;

  void drawBlossomCluster(Canvas& c, Mulberry& rng, float cx, float cy, float spread) {
    const int puffs = 3 + static_cast<int>(rng() * 3);
    for (int i = 0; i < puffs; ++i) {
      const float px = cx + rr(rng, -spread, spread);
      const float py = cy + rr(rng, -spread, spread);
      const float r = rr(rng, spread * 0.6f, spread * 1.15f);
      c.globalAlpha = rr(rng, 0.45f, 0.8f);
      const ImU32 col = BLOSSOM_COLORS[static_cast<int>(rng() * 4)];
      c.fillCircle(px, py, r, col);
    }
    // One crisp little five-petal flower on a minority of clusters.
    if (rng() < 0.28f) {
      const float fx = cx + rr(rng, -spread * 0.6f, spread * 0.6f);
      const float fy = cy + rr(rng, -spread * 0.6f, spread * 0.6f);
      const float fs = rr(rng, spread * 0.26f, spread * 0.38f);
      c.save();
      c.translate(fx, fy);
      c.rotate(rng() * kPi);
      c.globalAlpha = 0.9f;
      for (int p = 0; p < 5; ++p) {
        c.save();
        c.rotate(p / 5.0f * kTau);
        drawPetalShape(c, fs, hex("#fff2f8"));
        c.restore();
      }
      c.fillCircle(0, 0, fs * 0.32f, hex("#f9c0d8"));
      c.restore();
    }
    c.globalAlpha = 1;
  }

  void growBranch(Canvas& c, Mulberry& rng, float x, float y, float len, float angle, float lineWidth, int depth) {
    // Slight curve on each limb reads far more organic than straight sticks.
    const float curve = rr(rng, -0.28f, 0.28f);
    const float midAngle = angle + curve * 0.5f;
    const float ex = x + std::cos(angle + curve) * len;
    const float ey = y + std::sin(angle + curve) * len;
    const float cx = x + std::cos(midAngle) * len * 0.5f;
    const float cy = y + std::sin(midAngle) * len * 0.5f;

    const int ci = std::min(2, 3 - std::min(3, depth));
    c.beginPath();
    c.moveTo(x, y);
    c.quadTo(cx, cy, ex, ey);
    c.stroke(TRUNK_COLORS[std::max(0, ci)], lineWidth, true);

    if (depth <= 0 || len < 18) {
      if (blossoms.size() < MAX_BLOSSOMS) blossoms.push_back({ex, ey, rr(rng, 16, 30)});
      return;
    }
    // Blossoms also cling along the upper, thinner limbs — not just the tips.
    if (depth <= 2 && rng() < 0.5f && blossoms.size() < MAX_BLOSSOMS) blossoms.push_back({ex, ey, rr(rng, 13, 22)});

    const int children = rng() < 0.2f && depth >= 3 ? 3 : 2;
    for (int i = 0; i < children; ++i) {
      const float spread = rr(rng, 0.3f, 0.66f) * (i % 2 == 0 ? 1 : -1);
      const float nextLen = len * rr(rng, 0.68f, 0.82f);
      growBranch(c, rng, ex, ey, nextLen, angle + curve + spread, lineWidth * 0.72f, depth - 1);
    }
    // Occasional straight-ish continuation keeps the canopy from splitting too
    // symmetrically — restricted to the lower limbs.
    if (depth >= 4 && rng() < 0.45f) {
      const float a = angle + curve + rr(rng, -0.15f, 0.15f);
      growBranch(c, rng, ex, ey, len * 0.72f, a, lineWidth * 0.7f, depth - 1);
    }
  }

  void buildLayers() {
    const float baseX = width * 0.24f;
    const float trunkLen = std::max(140.0f, height * 0.22f);
    blossoms.clear();
    Mulberry rng(0x5a4b12);
    const int depth = width < 720 ? 5 : 6;
    // Lean the trunk gently up-and-right so the canopy sprawls across the top.
    Canvas& bc = branchLayer.beginRecord();
    growBranch(bc, rng, baseX, height + 8, trunkLen, -kPi / 2 + 0.18f, std::max(18.0f, trunkLen * 0.15f), depth);
    // Baked like the canvas layers: the sway shear moves the top edge at most a
    // few percent of the height, so a small margin past the scene is enough.
    const float pad = 40 + height * 0.05f;
    const ImVec4 clip(-pad, -pad, width + pad, height + pad);
    branchLayer.endRecordBaked(clip);

    Canvas& cc = canopyLayer.beginRecord();
    Mulberry clusterRng(0x1f77b4);
    for (const BlossomPoint& b : blossoms) drawBlossomCluster(cc, clusterRng, b.x, b.y, b.r);
    canopyLayer.endRecordBaked(clip);

    float minX = width, minY = height, maxX = 0, maxY = 0;
    for (const BlossomPoint& b : blossoms) {
      minX = std::min(minX, b.x);
      minY = std::min(minY, b.y);
      maxX = std::max(maxX, b.x);
      maxY = std::max(maxY, b.y);
    }
    canopy = {minX, minY, std::max(1.0f, maxX - minX), std::max(1.0f, maxY - minY)};
  }

  Petal spawnPetal(bool fresh) {
    // Petals are born within the canopy footprint and drift down & across.
    return Petal{canopy.x + rnd() * canopy.w,
                 fresh ? -20 : canopy.y + rnd() * canopy.h,
                 4 + rnd() * 4,
                 rnd() * kTau,
                 (rnd() - 0.5f) * 0.06f,
                 22 + rnd() * 24,
                 18 + rnd() * 26,
                 rnd() * kTau,
                 PETAL_COLORS[static_cast<int>(rnd() * 3)]};
  }

  void build(float w, float h) {
    width = w;
    height = h;
    buildLayers();
    const int petalCount = std::max(20, std::min(46, static_cast<int>(std::round(width / 34))));
    petals.clear();
    for (int i = 0; i < petalCount; ++i) petals.push_back(spawnPetal(false));
  }

  void tick(const SceneFrame& f) {
    if (life.needsBuild(f)) build(f.max.x - f.min.x, f.max.y - f.min.y);
    else if (!branchLayer.valid() || !canopyLayer.valid()) buildLayers();
    const float elapsed = static_cast<float>(f.time);
    const float dt = std::min(0.05f, f.dt);
    ctx.begin(f.dl, f.min);

    // Two detuned sines read as a breeze that swells and eases rather than a
    // metronome; the slow envelope adds occasional stronger gusts.
    const float envelope = 0.55f + 0.45f * std::sin(elapsed * 0.17f);
    const float swayBase = (std::sin(elapsed * 0.5f) * 0.65f + std::sin(elapsed * 0.21f + 1.3f) * 0.35f) * envelope;

    // --- soft dawn glow behind everything (reskin: glow sprites, a wide wash
    // and a warmer core, instead of a full-screen radial ring mesh) ---
    ImDrawList* dl = f.dl;
    const ImVec2 sun(f.min.x + width * 0.72f, f.min.y + height * 0.18f);
    const float big = std::max(width, height);
    scene::glow(dl, sun, big * 0.9f, rgbaf(255, 244, 249, 0.5f));
    scene::glow(dl, sun, big * 0.28f, rgbaf(255, 236, 222, 0.45f));
    // Far layer: slow, small, out-of-focus petals drifting behind the tree.
    for (int i = 0; i < 16; ++i) {
      const float k = std::fmod(i * 0.618034f, 1.0f), j = std::fmod(i * 0.381966f + 0.2f, 1.0f);
      float x = std::fmod(k * (width + 80) + elapsed * (6 + 6 * j), width + 80);
      float y = std::fmod(j * (height + 80) + elapsed * (9 + 5 * k), height + 80);
      x += std::sin(elapsed * 0.4f + i) * 10;
      scene::dot(dl, ImVec2(f.min.x + x - 40, f.min.y + y - 40), 3.5f + 3 * j, rgbaf(247, 170, 202, 0.22f + 0.12f * k), 0.9f);
    }
    // A soft ground shadow anchors the trunk (stays put; it isn't swayed), and a
    // low blush of mist seats the tree.
    const float trunkLen = std::max(140.0f, height * 0.22f);
    scene::vband(dl, f.min.x, f.max.y - height * 0.16f, f.max.x, f.max.y, rgbaf(255, 236, 244, 0), rgbaf(255, 236, 244, 0.35f));
    scene::glowEllipse(dl, ImVec2(f.min.x + width * 0.24f, f.max.y - 4), trunkLen * 0.9f, 26, mulAlpha(hex("#b25a86"), 0.2f));

    // Blit a layer through a shear anchored at the ground line, so the base
    // stays planted and everything above it leans by `lean` px/px.
    auto swayed = [&](float lean, float bob) {
      return Mat2D{1, 0, 0, 1, f.min.x, f.min.y}.mul(Mat2D{1, 0, -lean, 1, lean * height, bob});
    };
    branchLayer.blit(f.dl, swayed(swayBase * TRUNK_SWAY, 0), TREE_ALPHA);
    // The canopy leans further and bobs slightly, so blossom masses drift
    // against the limbs holding them.
    canopyLayer.blit(f.dl, swayed(swayBase * CANOPY_SWAY, std::sin(elapsed * 0.75f) * 2.5f), TREE_ALPHA);

    const float wind = std::sin(elapsed * 0.3f) * 0.6f + 0.5f;  // 0..1-ish gentle gusts
    for (Petal& p : petals) {
      p.swayPhase += dt * 1.4f;
      p.y += p.fall * dt;
      p.x += std::sin(p.swayPhase) * p.sway * dt + wind * 14 * dt;
      // (per-frame spin in the TypeScript, scaled to 60 Hz frames)
      p.rot += (p.spin + wind * 0.01f) * dt * 60;
      if (p.y > height + 20 || p.x > width + 30) p = spawnPetal(true);
      ctx.save();
      ctx.translate(p.x, p.y);
      ctx.rotate(p.rot);
      // Depth from size: small petals are further away and fainter.
      ctx.globalAlpha = 0.6f + (p.size - 4) / 4 * 0.32f;
      drawPetalShape(ctx, p.size, p.color);
      ctx.restore();
    }
  }
};

void drawSakura(const SceneFrame& f) {
  static Sakura scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("sakura", shiba::ui::themes_b::drawSakura);
