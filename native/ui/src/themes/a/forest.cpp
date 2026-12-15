// theme/themes/forest.tsx: a deep, crowded evergreen forest drawn procedurally:
// three depth layers of layered fir trees fading back into atmospheric haze,
// over a dark forest floor, with leaves tumbling down on a gentle wind. The
// treeline is deterministic (seeded RNG).
//
// Living in the scene: birds cross the sky behind the treetops, fireflies drift
// through the understory, and a few ground animals (rabbits, foxes, a deer)
// wander along the forest floor in front of the far treeline and behind the
// near row, pausing to graze and occasionally turning back.
//
// The TS bakes the treeline into two offscreen canvases (back and front) and
// blits them at full opacity; redrawing the same shapes every frame from the
// same seeds gives an identical picture.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/baked_layer.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

const ImU32 TRUNK_COLOR = css("#6b4326");
const ImU32 TRUNK_SHADOW = css("#4a2c17");
const ImU32 TRUNK_HIGHLIGHT = css("#835636");
constexpr std::array<const char*, 6> LEAF_COLORS = {"#5fae5f", "#3f9d54", "#2f8f47", "#e0a53a", "#d9773a", "#c94f2e"};

// Each layer is drawn back-to-front. Further layers are smaller, lighter and
// bluer (aerial perspective); the near layer is big, dark and rich.
struct Layer {
  uint32_t seed;
  float baseline;  // fraction of height where the trees are rooted
  float minH, maxH;  // tree height as a fraction of viewport height
  float spacing;   // px between trunks (smaller = more crowded)
  const char* colors[2];  // [tier fill, shadow side]
  float round;     // chance a tree is a rounded broadleaf instead of a fir
  // Trunk length as a fraction of tree height, which also sets where the canopy
  // starts. The near row runs long so its foliage leaves a clear band for the
  // animals to walk in.
  float trunkFrac;
};

constexpr std::array<Layer, 3> LAYERS = {{
    {0x1a2b, 0.64f, 0.2f, 0.3f, 54, {"#8fc4a6", "#78b394"}, 0.15f, 0.26f},
    {0x3c4d, 0.8f, 0.3f, 0.42f, 74, {"#3f9160", "#2f7a4c"}, 0.22f, 0.26f},
    {0x5e6f, 0.97f, 0.4f, 0.54f, 100, {"#1d5f36", "#12492a"}, 0.18f, 0.44f},
}};

struct Leaf {
  float x, y, size, rot, spin, fall, sway, swayPhase, flip;
  ImU32 color;
};

enum class Species { Rabbit, Fox, Deer };

// A ground animal walking the forest floor. `y` is its feet line, `dir` which
// way it faces, `gait` the leg/hop cycle, and `rest` how long it stays parked.
struct Critter {
  Species species;
  float x, y, scale;
  int dir;
  float speed, gait, rest, nextRest;
};

struct Bird {
  float x, y, scale;
  int dir;
  float speed, flap, flapRate;
};

struct Firefly {
  float x, y, phase, rate, drift, radius;
};

struct State {
  float width = 0, height = 0;
  std::vector<Leaf> leaves;
  std::vector<Critter> critters;
  std::vector<Bird> birds;
  std::vector<Firefly> fireflies;
  double simTime = 0;
  FixedStep step;
} g;

// Reskin: the treeline is static, so it is baked into two textures (back and
// front, like the TS's two offscreen canvases) and blitted as one quad each,
// instead of re-tessellating every tree every frame. Kept outside State
// (textures are not copyable); invalidated on remount.
BakedLayer g_back, g_front;

float firTrunkH(float h, float frac) { return std::max(10.0f, h * frac); }
float broadTrunkH(float h, float frac) { return std::max(12.0f, h * std::max(0.4f, frac)); }

// A tall, chunky log so the trunk reads clearly below the canopy.
void drawTrunk(Painter& c, float x, float baseY, float w, float trunkH) {
  const float trunkW = std::max(5.0f, w * 0.16f);
  const float tx = x - trunkW / 2;
  const float ty = baseY - trunkH;
  c.fillRect(tx, ty, trunkW, trunkH, TRUNK_COLOR);
  c.fillRect(tx, ty, trunkW * 0.34f, trunkH, TRUNK_HIGHLIGHT);
  c.fillRect(tx + trunkW * 0.72f, ty, trunkW * 0.28f, trunkH, TRUNK_SHADOW);
}

void drawFirCanopy(Painter& c, float x, float baseY, float w, float h, ImU32 fill, ImU32 shadow, float trunkFrac) {
  const float trunkH = firTrunkH(h, trunkFrac);
  const float canopyTop = baseY - h;
  // Start the canopy just above the top of the trunk so the log stays visible.
  const float canopyBottom = baseY - trunkH * 0.82f;
  const float canopyH = canopyBottom - canopyTop;
  // Three overlapping triangular tiers, widest at the bottom.
  const int tiers = 3;
  for (int i = 0; i < tiers; i++) {
    const float apexY = canopyTop + canopyH * (static_cast<float>(i) / tiers) * 0.5f;
    const float tierBottomY = canopyBottom - canopyH * (static_cast<float>(i) / tiers) * 0.78f;
    const float halfW = (w / 2) * (1 - i * 0.2f);
    // shadow half (right side a touch darker for form)
    c.beginPath();
    c.moveTo(x, apexY);
    c.lineTo(x + halfW, tierBottomY);
    c.lineTo(x, tierBottomY);
    c.closePath();
    c.fill(shadow);
    // lit half
    c.beginPath();
    c.moveTo(x, apexY);
    c.lineTo(x - halfW, tierBottomY);
    c.lineTo(x, tierBottomY);
    c.closePath();
    c.fill(fill);
  }
}

void drawBroadleafCrown(Painter& c, SeededRng& rng, float x, float baseY, float w, float h, ImU32 fill, ImU32 shadow,
                        float trunkFrac) {
  const float trunkH = broadTrunkH(h, trunkFrac);
  // A blobby round crown built from overlapping circles.
  const float crownY = baseY - trunkH - (h - trunkH) * 0.42f;
  const float r = (h - trunkH) * 0.5f;
  const int puffs = 6;
  for (int i = 0; i < puffs; i++) {
    const float px = x + (rng.f() - 0.5f) * w * 0.7f;
    const float py = crownY + (rng.f() - 0.5f) * r * 0.9f;
    const float pr = r * (0.5f + rng.f() * 0.5f);
    c.fillCircle(px, py, pr, i % 2 == 0 ? fill : shadow);
  }
}

// The TS draws the far layers + understory on the back canvas and the near row
// on the front canvas; `front` picks which half to paint now.
void drawTreeline(Painter& c, bool front) {
  const float width = g.width, height = g.height;
  for (size_t li = 0; li < LAYERS.size(); ++li) {
    const Layer& layer = LAYERS[li];
    const bool isFront = li == LAYERS.size() - 1;
    if (isFront && !front) {
      // Reskin: soft sun shafts slanting down from the upper right through the
      // gaps, and a low mist pooled at the foot of the middle row (baked).
      const ImVec2 o = c.transform().apply(ImVec2(0, 0));
      for (int i = 0; i < 4; ++i) {
        const float tx = width * (0.52f + 0.13f * i);
        lightShaft(c.dl, ImVec2(o.x + tx, o.y), 26.0f + 10 * (i % 2), ImVec2(o.x + tx - width * 0.22f, o.y + height * 0.82f),
                   90.0f + 30 * (i % 3), rgbaf(255, 248, 210, 0.13f - 0.02f * i));
      }
      vband(c.dl, o.x, o.y + height * 0.66f, o.x + width, o.y + height * 0.8f, rgbaf(226, 242, 232, 0), rgbaf(226, 242, 232, 0.2f));
      // A dark, opaque understory painted behind the front row so the trunks
      // stand against forest shadow, never sky. It belongs to the BACK canvas:
      // the animals walk on top of it and behind the near trunks.
      const GradientStop2 under[] = {
          {0, rgbaf(13, 48, 26, 0)}, {0.6f, rgbaf(11, 42, 23, 0.85f)}, {1, css("#0a3a1e")}};
      c.beginPath();
      c.rect(0, height * 0.73f, width, height - height * 0.73f);
      c.fillLinear(0, height * 0.73f, 0, height * 0.92f, under);
      continue;
    }
    if (isFront != front) continue;
    SeededRng rng(layer.seed);
    const float baseY = height * layer.baseline;
    if (!isFront) {
      // A soft haze band behind each further-back layer reads as depth/mist.
      const GradientStop2 haze[] = {{0, rgbaf(255, 255, 255, 0)}, {1, rgbaf(235, 245, 240, 0.14f - li * 0.04f)}};
      c.beginPath();
      c.rect(0, baseY - height * layer.maxH, width, height * layer.maxH);
      c.fillLinear(0, baseY - height * layer.maxH, 0, baseY, haze);
    }
    const ImU32 fill = css(layer.colors[0]), shadow = css(layer.colors[1]);
    // Overshoot both edges so the treeline never shows a gap at the sides, and
    // jitter each trunk off the grid so it doesn't look planted in rows.
    for (float x = -layer.spacing; x < width + layer.spacing; x += layer.spacing) {
      const float jx = x + (rng.f() - 0.5f) * layer.spacing * 0.9f;
      const float h = height * (layer.minH + rng.f() * (layer.maxH - layer.minH));
      const float w = h * (0.62f + rng.f() * 0.22f);
      const float by = baseY + (rng.f() - 0.5f) * height * 0.02f;
      if (rng.f() < layer.round) {
        const float bw = w * 1.1f;
        drawTrunk(c, jx, by, bw, broadTrunkH(h, layer.trunkFrac));
        drawBroadleafCrown(c, rng, jx, by, bw, h, fill, shadow, layer.trunkFrac);
      } else {
        drawTrunk(c, jx, by, w, firTrunkH(h, layer.trunkFrac));
        drawFirCanopy(c, jx, by, w, h, fill, shadow, layer.trunkFrac);
      }
    }
  }
}

Leaf spawnLeaf(bool fresh) {
  auto r = [] { return static_cast<float>(random()); };
  Leaf l{};
  l.x = r() * g.width;
  l.y = fresh ? -30 : r() * g.height;
  l.size = 6 + r() * 8;
  l.rot = r() * kPi * 2;
  l.spin = (r() - 0.5f) * 0.08f;
  l.fall = 26 + r() * 34;
  l.sway = 24 + r() * 40;
  l.swayPhase = r() * kPi * 2;
  l.flip = 0.6f + r() * 0.4f;
  l.color = css(LEAF_COLORS[static_cast<size_t>(r() * LEAF_COLORS.size()) % LEAF_COLORS.size()]);
  return l;
}

// --- animals -------------------------------------------------------------

void speciesScale(Species s, float& lo, float& hi) {
  switch (s) {
    case Species::Rabbit: lo = 22, hi = 30; break;
    case Species::Fox: lo = 30, hi = 40; break;
    case Species::Deer: lo = 58, hi = 76; break;
  }
}
void speciesSpeed(Species s, float& lo, float& hi) {
  switch (s) {
    case Species::Rabbit: lo = 46, hi = 74; break;
    case Species::Fox: lo = 58, hi = 88; break;
    case Species::Deer: lo = 26, hi = 42; break;
  }
}

Critter spawnCritter(Species species, bool offscreen) {
  const int dir = random() < 0.5 ? 1 : -1;
  float sMin, sMax, vMin, vMax;
  speciesScale(species, sMin, sMax);
  speciesSpeed(species, vMin, vMax);
  // Deeper animals walk higher up the floor and are drawn smaller.
  const float depth = static_cast<float>(random());
  Critter c{};
  c.species = species;
  c.x = offscreen ? (dir == 1 ? -80.0f : g.width + 80) : rnd(0, g.width);
  // Kept just clear of the bottom edge so no animal is half cut off.
  c.y = g.height * (0.865f + depth * 0.095f);
  c.scale = rnd(sMin, sMax) * (0.78f + depth * 0.3f);
  c.dir = dir;
  c.speed = rnd(vMin, vMax) * (0.8f + depth * 0.3f);
  c.gait = static_cast<float>(random()) * kPi * 2;
  c.rest = 0;
  c.nextRest = rnd(2.5f, 7);
  return c;
}

Bird spawnBird(bool offscreen) {
  const int dir = random() < 0.5 ? 1 : -1;
  Bird b{};
  b.x = offscreen ? (dir == 1 ? rnd(-260, -40) : g.width + rnd(40, 260)) : rnd(0, g.width);
  b.y = g.height * rnd(0.05f, 0.3f);
  b.scale = rnd(6, 13);
  b.dir = dir;
  b.speed = rnd(52, 105);
  b.flap = static_cast<float>(random()) * kPi * 2;
  b.flapRate = rnd(7, 11);
  return b;
}

Firefly spawnFirefly() {
  return Firefly{rnd(0, g.width), g.height * rnd(0.72f, 0.98f), static_cast<float>(random()) * kPi * 2, rnd(0.7f, 1.9f),
                 rnd(-14, 14), rnd(1.4f, 2.6f)};
}

// Each animal is drawn in a local frame where (0, 0) is between its feet and -y
// is up, then scaled by `s`.
void drawRabbit(Painter& c, float s, float gait, bool moving) {
  const float hop = moving ? std::max(0.0f, std::sin(gait)) : 0;
  c.translate(0, -hop * s * 0.5f);
  const float stretch = moving ? 1 + hop * 0.12f : 1;
  const ImU32 fur = css("#8a7361");

  // hind legs (stretched out behind mid-hop)
  const ImU32 legs = css("#6f5947");
  c.fillEllipse(-s * 0.28f, -s * 0.16f, s * 0.22f * stretch, s * 0.15f, hop * 0.4f, legs);
  c.fillEllipse(s * 0.22f, -s * 0.12f, s * 0.13f, s * 0.11f, 0, legs);

  // body
  c.fillEllipse(0, -s * 0.42f, s * 0.48f * stretch, s * 0.33f, moving ? -hop * 0.12f : 0, fur);
  // pale belly
  c.fillEllipse(0, -s * 0.28f, s * 0.34f, s * 0.14f, 0, rgbaf(242, 236, 226, 0.5f));

  // tail puff
  c.fillCircle(-s * 0.48f, -s * 0.46f, s * 0.13f, css("#f2ece2"));

  // head
  c.fillEllipse(s * 0.42f, -s * 0.68f, s * 0.24f, s * 0.21f, 0, fur);

  // ears — laid back a little when hopping, upright when still
  const float earLean = moving ? 0.5f + hop * 0.5f : 0.12f;
  for (float off : {-0.06f, 0.08f}) {
    c.save();
    c.translate(s * (0.42f + off), -s * 0.84f);
    c.rotate(-0.25f + earLean);
    c.fillEllipse(0, -s * 0.2f, s * 0.07f, s * 0.24f, 0, fur);
    c.fillEllipse(0, -s * 0.2f, s * 0.035f, s * 0.17f, 0, css("#c99f95"));
    c.restore();
  }

  // eye + nose
  c.fillCircle(s * 0.5f, -s * 0.72f, s * 0.045f, css("#20160f"));
  c.fillCircle(s * 0.64f, -s * 0.63f, s * 0.035f, css("#d98f96"));
}

void drawFox(Painter& c, float s, float gait, bool moving) {
  const float swing = moving ? std::sin(gait) : 0;
  const float swing2 = moving ? std::sin(gait + kPi * 0.6f) : 0;
  const float bounce = moving ? std::fabs(std::sin(gait)) * s * 0.05f : 0;
  c.translate(0, -bounce);

  // legs first so they sit behind the body
  const float legPairs[4][2] = {{-s * 0.3f, swing}, {-s * 0.22f, swing2}, {s * 0.28f, swing2}, {s * 0.36f, swing}};
  for (const auto& lp : legPairs) c.strokeLine(lp[0], -s * 0.34f, lp[0] + lp[1] * s * 0.16f, 0, css("#3b2a20"), s * 0.09f, LineCap::Round);

  // Bushy tail arcing up and back — it lifts a little with each stride.
  const float tailLift = moving ? swing * 0.14f : 0;
  const float tipX = -s * (1.0f + tailLift * 0.15f);
  const float tipY = -s * (0.72f + tailLift);
  c.beginPath();
  c.moveTo(-s * 0.38f, -s * 0.56f);
  c.quadraticCurveTo(-s * 0.82f, -s * (0.32f + tailLift), tipX, tipY);
  c.quadraticCurveTo(-s * 0.72f, -s * (0.62f + tailLift), -s * 0.34f, -s * 0.4f);
  c.closePath();
  c.fill(css("#c96b2b"), true);
  c.fillCircle(tipX, tipY, s * 0.1f, css("#f7e6d2"));

  // body
  const ImU32 fur = css("#d2762f");
  c.fillEllipse(0, -s * 0.5f, s * 0.5f, s * 0.24f, 0, fur);
  // pale chest/underside, kept narrow so it reads as marking not a blob
  c.fillEllipse(s * 0.08f, -s * 0.38f, s * 0.26f, s * 0.06f, 0, css("#f2ddc6"));

  // head + pointed snout
  c.fillEllipse(s * 0.5f, -s * 0.66f, s * 0.2f, s * 0.17f, 0, fur);
  c.beginPath();
  c.moveTo(s * 0.58f, -s * 0.72f);
  c.lineTo(s * 0.86f, -s * 0.6f);
  c.lineTo(s * 0.58f, -s * 0.54f);
  c.closePath();
  c.fill(fur);
  // ears
  for (float ox : {0.38f, 0.56f}) {
    c.beginPath();
    c.moveTo(s * ox, -s * 0.78f);
    c.lineTo(s * (ox + 0.06f), -s * 1.0f);
    c.lineTo(s * (ox + 0.14f), -s * 0.76f);
    c.closePath();
    c.fill(css("#a1521d"));
  }
  // eye + nose (one canvas path; the joining line encloses no area)
  c.fillCircle(s * 0.55f, -s * 0.7f, s * 0.04f, css("#20160f"));
  c.fillCircle(s * 0.86f, -s * 0.6f, s * 0.045f, css("#20160f"));
}

void drawDeer(Painter& c, float s, float gait, bool moving) {
  const float swing = moving ? std::sin(gait) : 0;
  const float swing2 = moving ? std::sin(gait + kPi) : 0;
  const ImU32 hide = css("#a0714a");

  const float legs[4][2] = {{-s * 0.3f, swing}, {-s * 0.22f, swing2 * 0.7f}, {s * 0.24f, swing2}, {s * 0.32f, swing * 0.7f}};
  for (const auto& lg : legs) {
    c.beginPath();
    c.moveTo(lg[0], -s * 0.45f);
    c.quadraticCurveTo(lg[0] + lg[1] * s * 0.06f, -s * 0.24f, lg[0] + lg[1] * s * 0.13f, 0);
    c.stroke(css("#7d5533"), s * 0.055f, LineCap::Round);
  }

  // body
  c.fillEllipse(0, -s * 0.58f, s * 0.44f, s * 0.2f, 0, hide);
  // short tail
  c.fillEllipse(-s * 0.44f, -s * 0.62f, s * 0.07f, s * 0.1f, 0.3f, hide);

  // Neck sweeping up to the head, dipping when grazing (deliberately shallow).
  const float graze = moving ? 0 : 1;
  const float headX = s * (0.5f + graze * 0.12f);
  const float headY = -s * (0.95f - graze * 0.46f);
  c.beginPath();
  c.moveTo(s * 0.3f, -s * 0.62f);
  c.quadraticCurveTo(s * 0.46f, -s * (0.82f - graze * 0.26f), headX, headY);
  c.stroke(hide, s * 0.15f, LineCap::Round);

  // head + muzzle
  c.save();
  c.translate(headX, headY);
  c.rotate(graze * 0.5f);
  c.fillEllipse(0, 0, s * 0.16f, s * 0.1f, 0, hide);
  c.fillEllipse(s * 0.16f, s * 0.02f, s * 0.07f, s * 0.06f, 0, css("#8a5d3b"));
  // ear
  c.fillEllipse(-s * 0.1f, -s * 0.11f, s * 0.05f, s * 0.08f, -0.4f, hide);
  // eye
  c.fillCircle(s * 0.05f, -s * 0.02f, s * 0.028f, css("#20160f"));
  // antlers — a forked pair of pale tines, kept short so they stay legible
  for (float sgn : {-1.0f, 1.0f}) {
    const float bx = s * 0.03f * sgn;
    c.beginPath();
    c.moveTo(bx, -s * 0.08f);
    c.lineTo(bx - s * 0.05f, -s * 0.26f);
    c.moveTo(bx - s * 0.035f, -s * 0.17f);
    c.lineTo(bx + s * 0.07f, -s * 0.23f);
    c.moveTo(bx - s * 0.05f, -s * 0.26f);
    c.lineTo(bx - s * 0.14f, -s * 0.3f);
    c.stroke(css("#d9c7a7"), s * 0.038f, LineCap::Round);
  }
  c.restore();
}

void drawCritter(Painter& c, const Critter& cr) {
  const bool moving = cr.rest <= 0;
  c.save();
  // A soft contact shadow keeps them planted on the dark forest floor.
  c.fillEllipse(cr.x, cr.y + 1, cr.scale * 0.5f, cr.scale * 0.09f, 0, rgbaf(4, 20, 10, 0.28f));
  c.translate(cr.x, cr.y);
  c.scale(static_cast<float>(cr.dir), 1);
  switch (cr.species) {
    case Species::Rabbit: drawRabbit(c, cr.scale, cr.gait, moving); break;
    case Species::Fox: drawFox(c, cr.scale, cr.gait, moving); break;
    case Species::Deer: drawDeer(c, cr.scale, cr.gait, moving); break;
  }
  c.restore();
}

void drawBird(Painter& c, const Bird& b) {
  const float s = b.scale;
  const float beat = std::sin(b.flap);
  c.save();
  c.translate(b.x, b.y);
  c.scale(static_cast<float>(b.dir), 1);
  c.globalAlpha = 0.55f;
  // Two wing strokes whose tips rise and fall.
  c.beginPath();
  c.moveTo(-s, -beat * s * 0.62f);
  c.quadraticCurveTo(-s * 0.45f, beat * s * 0.16f, 0, 0);
  c.quadraticCurveTo(s * 0.45f, beat * s * 0.16f, s, -beat * s * 0.62f);
  c.stroke(css("#22402f"), std::max(1.2f, s * 0.17f), LineCap::Round);
  c.restore();
}

void drawLeaf(Painter& c, const Leaf& l) {
  c.save();
  c.translate(l.x, l.y);
  c.rotate(l.rot);
  c.globalAlpha = 0.85f;
  const float s = l.size;
  // center vein, drawn after the fill; its width shrinks with the x scale like
  // the canvas stroke does.
  const float sx = std::cos(l.swayPhase) * l.flip;
  c.save();
  // A wobbling horizontal scale makes each leaf tumble as if catching the air.
  c.scale(sx, 1);
  c.beginPath();
  c.moveTo(0, -s);
  c.quadraticCurveTo(s * 0.82f, -s * 0.15f, 0, s);
  c.quadraticCurveTo(-s * 0.82f, -s * 0.15f, 0, -s);
  c.closePath();
  c.fill(l.color);
  c.restore();
  const float vein = std::max(0.6f, s * 0.08f) * std::fabs(sx);
  if (vein > 0.05f) c.strokeLine(0, -s * 0.82f, 0, s * 0.82f, rgbaf(255, 255, 255, 0.35f), vein);
  c.restore();
}

void updateCritters(float dt) {
  for (Critter& cr : g.critters) {
    if (cr.rest > 0) {
      cr.rest -= dt;
      continue;
    }
    cr.nextRest -= dt;
    if (cr.nextRest <= 0) {
      // Stop to graze/sniff, and sometimes turn around before moving on.
      cr.rest = rnd(1.2f, 3.4f);
      cr.nextRest = rnd(3, 8);
      if (random() < 0.4) cr.dir = -cr.dir;
      continue;
    }
    cr.x += cr.speed * cr.dir * dt;
    // Rabbits hop (one bound per cycle); the others take smooth strides.
    cr.gait += dt * (cr.species == Species::Rabbit ? 7.5f : cr.speed / cr.scale * 2.4f);
    const float margin = cr.scale * 1.6f;
    if (cr.x < -margin || cr.x > g.width + margin) cr = spawnCritter(cr.species, true);
  }
}

void build(float width, float height) {
  g.width = width;
  g.height = height;
  const int leafCount = std::max(20, std::min(64, static_cast<int>(std::round(width / 24))));
  g.leaves.clear();
  for (int i = 0; i < leafCount; ++i) g.leaves.push_back(spawnLeaf(false));
  // One deer plus a handful of small animals — sized to the window.
  const int smallCount = std::max(3, std::min(6, static_cast<int>(std::round(width / 380))));
  std::vector<Species> roster = {Species::Deer};
  for (int i = 0; i < smallCount; i++) roster.push_back(i % 2 == 0 ? Species::Rabbit : Species::Fox);
  g.critters.clear();
  for (Species sp : roster) g.critters.push_back(spawnCritter(sp, false));
  const int birdCount = std::max(4, std::min(10, static_cast<int>(std::round(width / 220))));
  g.birds.clear();
  for (int i = 0; i < birdCount; ++i) g.birds.push_back(spawnBird(false));
  const int fireflyCount = std::max(8, std::min(20, static_cast<int>(std::round(width / 110))));
  g.fireflies.clear();
  for (int i = 0; i < fireflyCount; ++i) g.fireflies.push_back(spawnFirefly());
}

void simulateFrame(float dt) {
  g.simTime += dt;
  const float elapsed = static_cast<float>(g.simTime);
  for (Bird& b : g.birds) {
    b.x += b.speed * b.dir * dt;
    b.flap += dt * b.flapRate;
    b.y += std::sin(elapsed * 0.6f + b.x * 0.004f) * 6 * dt;
    if (b.dir == 1 ? b.x > g.width + 60 : b.x < -60) b = spawnBird(true);
  }
  updateCritters(dt);
  for (Firefly& f : g.fireflies) {
    f.phase += dt * f.rate;
    f.x += std::sin(f.phase * 0.7f) * f.drift * dt;
    f.y += std::cos(f.phase) * 6 * dt;
  }
  const float wind = std::sin(elapsed * 0.35f) * 0.6f + 0.4f;  // gentle gusts
  for (Leaf& l : g.leaves) {
    l.swayPhase += dt * 2.2f;
    l.y += l.fall * dt;
    l.x += std::sin(l.swayPhase) * l.sway * dt + wind * 18 * dt;
    l.rot += l.spin + wind * 0.008f;
    if (l.y > g.height + 30 || l.x > g.width + 40) l = spawnLeaf(true);
  }
}

void drawForest(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted) {
    g = State{};
    g_back.invalidate();
    g_front.invalidate();
  }
  if (f.restarted || width != g.width || height != g.height) build(width, height);

  const int steps = g.step.advance(f.dt);
  for (int i = 0; i < steps; ++i) simulateFrame(g.step.step);

  Painter c(f.dl, f.min);
  // Birds fly before the treeline, so treetops occlude them.
  for (const Bird& b : g.birds) drawBird(c, b);

  g_back.draw(f.dl, f.min, width, height, 1.0f, [&](Painter& p) { drawTreeline(p, false); });

  // Ground animals walk in front of the far treeline but BEHIND the whole near
  // row. Painted far-to-near amongst themselves.
  std::vector<const Critter*> order;
  for (const Critter& cr : g.critters) order.push_back(&cr);
  std::stable_sort(order.begin(), order.end(), [](const Critter* a, const Critter* b) { return a->y < b->y; });
  for (const Critter* cr : order) drawCritter(c, *cr);

  g_front.draw(f.dl, f.min, width, height, 1.0f, [&](Painter& p) { drawTreeline(p, true); });

  // Fireflies hover in the understory, in front of the near trunks: a soft
  // glow sprite with a bright core (eased pulse).
  const ImU32 glowCol = css("#f4f18a");
  for (const Firefly& ff : g.fireflies) {
    const float s = std::max(0.0f, std::sin(ff.phase * 1.6f));
    const float pulse = 0.25f + 0.75f * s * s * (3 - 2 * s);
    const ImVec2 p(f.min.x + ff.x, f.min.y + ff.y);
    glow(f.dl, p, ff.radius * 6.0f, alphaMul(glowCol, pulse * 0.45f));
    scene::dot(f.dl, p, ff.radius, alphaMul(css("#fffbd0"), pulse * 0.95f));
  }

  for (const Leaf& l : g.leaves) drawLeaf(c, l);
}

SHIBA_THEME_SCENE("forest", drawForest);

}  // namespace
}  // namespace shiba::ui
