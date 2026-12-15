// theme/themes/snow.tsx: a dusk winter scene: twinkling stars, two depths of
// falling snow, a bumpy snow crest, Christmas trees with twinkling string lights
// and snowmen. Click anywhere and the nearest snowman throws a snowball at the
// spot; it splats into a puff of flecks.
#include <cmath>
#include <vector>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

// --- Scene tuning ------------------------------------------------------------
constexpr float GRAVITY = 1400;       // px/s² pulling puff particles back down
constexpr float SNOWBALL_DUR = 0.55f; // seconds a thrown snowball spends in the air
constexpr float SNOWBALL_ARC = 140;   // px of extra height at the top of the throw arc
constexpr int PUFF_COUNT = 14;        // flecks of snow kicked up when a snowball splats
constexpr float FALL_MIN = 26;        // px/s downward for the most distant flakes
constexpr float FALL_SPAN = 60;       // extra px/s for the nearest flakes

// Dusk winter palette — deeper greens and cooler snow so the scene reads as
// twilight rather than midday, letting the tree lights glow.
const ImU32 TREE_DARK = hex("#154732");
const ImU32 TREE_LIGHT = hex("#1f6144");
const ImU32 SNOW_WHITE = hex("#f4f9ff");
const ImU32 SNOW_SHADE = hex("#b9cee8");
// Warm string-light colors that cycle bulb-to-bulb down each tree.
const ImU32 LIGHT_COLORS[] = {hex("#ff5a5a"), hex("#ffd24a"), hex("#5ad1ff"), hex("#7dff8a"), hex("#ff8be0")};

struct Flake {
  float x, y;
  float depth;  // 0 (far, small, slow) → 1 (near, big, fast)
  float wobblePhase, wobbleSpeed;
};
struct Tree {
  float x, scale, phase;
};
struct Star {
  float x, y, r, phase;
};
struct Snowman {
  float x, scale, arm;  // arm: 0 rest → 1 raised
};
struct Snowball {
  float sx, sy, tx, ty;
  float t;  // 0 → 1 progress along the arc
  float r;
};
struct Puff {
  float x, y, vx, vy, life, maxLife, size;
};

struct Snow {
  SceneLife life;
  ImVec2 lastMouse{-9999, -9999};
  Canvas ctx;
  float width = 0, height = 0, groundY = 0;
  std::vector<Flake> flakes;
  std::vector<Tree> trees;
  std::vector<Snowman> snowmen;
  std::vector<Star> stars;
  std::vector<float> drift;
  std::vector<Snowball> snowballs;
  std::vector<Puff> puffs;
  // Reskin: the tree bodies never change, so they are baked into one texture;
  // only their lights are drawn live.
  Layer treeLayer;

  Flake makeFlake(bool spawnAnywhere) {
    const float depth = std::pow(rnd(), 1.5f);
    return Flake{rnd(0, width), spawnAnywhere ? rnd(0, height) : rnd(-height * 0.3f, -10), depth, rnd(0, kTau),
                 rnd(0.6f, 1.8f)};
  }

  void build(float w, float h) {
    width = w;
    height = h;
    groundY = height - std::min(90.0f, height * 0.12f);

    const int count = std::max(60, std::min(220, static_cast<int>(std::round(width * height / 7000))));
    flakes.clear();
    for (int i = 0; i < count; ++i) flakes.push_back(makeFlake(true));

    // a gentle bumpy snow crest along the very bottom
    const int cols = std::max(10, static_cast<int>(std::round(width / 70)));
    drift.clear();
    for (int i = 0; i <= cols; ++i) drift.push_back(rnd(8, 22));

    // scatter a few trees and snowmen across the snowy ground, scaled to the
    // viewport so a wide window gets more scenery than a narrow one.
    const float base = std::max(0.7f, std::min(1.3f, width / 1200));
    trees = {{width * 0.08f, base * 1.15f, rnd(0, kTau)},
             {width * 0.24f, base * 0.85f, rnd(0, kTau)},
             {width * 0.72f, base * 0.95f, rnd(0, kTau)},
             {width * 0.92f, base * 1.25f, rnd(0, kTau)}};
    snowmen = {{width * 0.42f, base * 1.0f, 0}, {width * 0.6f, base * 0.82f, 0}};
    treeLayer.invalidate();

    // faint stars scattered across the upper sky, twinkling out of sync
    const int starCount = std::max(20, std::min(80, static_cast<int>(std::round(width * height / 26000))));
    stars.clear();
    for (int i = 0; i < starCount; ++i) stars.push_back({rnd(0, width), rnd(0, groundY * 0.7f), rnd(0.5f, 1.6f), rnd(0, kTau)});
    snowballs.clear();
    puffs.clear();
  }

  // --- drawing -------------------------------------------------------------
  void drawGround(float elapsed) {
    if (drift.empty()) return;
    const float step = width / (drift.size() - 1);
    ctx.beginPath();
    ctx.moveTo(0, height);
    ctx.lineTo(0, groundY);
    for (size_t i = 0; i < drift.size(); ++i) {
      const float sway = std::sin(elapsed * 0.5f + i * 0.7f) * 2;
      const float x = i * step;
      const float y = groundY - drift[i] - sway;
      if (i == 0) ctx.lineTo(x, y);
      else ctx.quadTo(((i - 1) * step + x) / 2, y, x, y);
    }
    ctx.lineTo(width, height);
    ctx.closePath();
    ctx.fillLinear(ImVec2(0, groundY - 40), ImVec2(0, height), {{0, SNOW_WHITE}, {1, SNOW_SHADE}});
  }

  void drawTreeBody(Canvas& c, const Tree& t) {
    const float s = t.scale;
    const float baseY = groundY - 4;
    const float w = 46 * s;  // half-width of the widest tier
    const float trunkH = 20 * s;
    c.save();
    c.translate(t.x, baseY);
    c.fillRect(-6 * s, -trunkH, 12 * s, trunkH, hex("#5c3618"));  // trunk
    // three stacked foliage tiers, dark base to light top
    struct Tier {
      float y, w, h;
      ImU32 c;
    };
    const Tier tiers[] = {{-trunkH, w, 60 * s, TREE_DARK},
                          {-trunkH - 34 * s, w * 0.78f, 56 * s, TREE_LIGHT},
                          {-trunkH - 66 * s, w * 0.54f, 52 * s, TREE_LIGHT}};
    for (const Tier& tier : tiers) {
      c.beginPath();
      c.moveTo(0, tier.y - tier.h);
      c.lineTo(-tier.w, tier.y);
      c.lineTo(tier.w, tier.y);
      c.closePath();
      c.fill(tier.c);
      // shaded right flank (the moon is up-left)
      c.beginPath();
      c.moveTo(0, tier.y - tier.h);
      c.lineTo(tier.w, tier.y);
      c.lineTo(tier.w * 0.15f, tier.y);
      c.closePath();
      c.fill(rgbaf(0, 20, 12, 0.18f));
      // dusting of snow riding on each tier's shoulders
      c.beginPath();
      c.moveTo(-tier.w * 0.85f, tier.y - tier.h * 0.12f);
      c.quadTo(0, tier.y - tier.h * 0.45f, tier.w * 0.85f, tier.y - tier.h * 0.12f);
      c.stroke(rgbaf(244, 249, 255, 0.8f), 3 * s, true);
    }
    // star on top
    const float topY = -trunkH - 66 * s - 52 * s;
    c.beginPath();
    {
      const float cx = 0, cy = topY - 6 * s, outer = 9 * s, inner = 4 * s;
      for (int i = 0; i < 10; ++i) {
        const float a = -kPi / 2 + i * kPi / 5;
        const float r = i % 2 == 0 ? outer : inner;
        if (i == 0) c.moveTo(cx + std::cos(a) * r, cy + std::sin(a) * r);
        else c.lineTo(cx + std::cos(a) * r, cy + std::sin(a) * r);
      }
      c.closePath();
    }
    c.fill(hex("#ffd54a"));
    c.restore();
  }

  void drawTreeLights(const Tree& t, float elapsed) {
    const float s = t.scale;
    const float baseY = groundY - 4;
    const float w = 46 * s;
    const float trunkH = 20 * s;
    ctx.save();
    ctx.translate(t.x, baseY);
    // warm light pooling on the snow under the tree
    ctx.glow(0, 4 * s, 70 * s, rgbaf(255, 214, 140, 0.16f));
    const float tierY[] = {-trunkH, -trunkH - 34 * s, -trunkH - 66 * s};
    const float tierW[] = {w, w * 0.78f, w * 0.54f};
    const float tierH[] = {60 * s, 56 * s, 52 * s};
    int bulb = 0;
    for (int ti = 0; ti < 3; ++ti) {
      // string lights: bulbs marched down each slanted edge, twinkling
      for (int dir : {-1, 1}) {
        const int n = 4;
        for (int i = 1; i <= n; ++i) {
          const float f = static_cast<float>(i) / (n + 1);
          const float bx = dir * tierW[ti] * f;
          const float by = tierY[ti] - tierH[ti] * (1 - f) + 2 * s;
          const ImU32 color = LIGHT_COLORS[bulb % 5];
          const float wave = 0.5f + 0.5f * std::sin(elapsed * 3 + t.phase + bulb * 1.3f);
          const float twinkle = 0.45f + 0.55f * wave * wave * (3 - 2 * wave);  // eased
          ctx.save();
          ctx.globalAlpha = twinkle;
          // shadowBlur 9*s in the colour of the bulb
          ctx.glow(bx, by, 2.2f * s + 9 * s * 0.9f, mulAlpha(color, 0.75f));
          ctx.fillCircle(bx, by, 2.2f * s, color);
          ctx.restore();
          bulb++;
        }
      }
    }
    // the star's glow
    const float topY = -trunkH - 66 * s - 52 * s;
    ctx.glow(0, topY - 6 * s, 9 * s + 14 * s * 0.9f, mulAlpha(hex("#ffe27a"), 0.7f + 0.15f * std::sin(elapsed * 1.7f + t.phase)));
    ctx.restore();
  }

  void drawSnowman(const Snowman& m) {
    const float s = m.scale;
    const float baseY = groundY - 4;
    ctx.save();
    ctx.translate(m.x, baseY);

    const float bottomR = 32 * s, midR = 23 * s, headR = 16 * s;
    const float bottomCY = -bottomR;
    const float midCY = bottomCY - bottomR * 0.82f - midR * 0.55f;
    const float headCY = midCY - midR * 0.7f - headR * 0.6f;

    // soft shadow on the snow
    ctx.beginPath();
    ctx.ellipse(0, 2 * s, bottomR * 1.05f, 7 * s, 0, 0, kTau);
    ctx.fill(rgbaf(120, 150, 190, 0.18f));

    // three snowballs
    const float balls[3][2] = {{bottomCY, bottomR}, {midCY, midR}, {headCY, headR}};
    for (const auto& b : balls) {
      const float cy = b[0], r = b[1];
      ctx.fillRadial(-r * 0.3f, cy - r * 0.3f, r * 0.2f, 0, cy, r, {{0, SNOW_WHITE}, {1, SNOW_SHADE}});
    }

    // stick arms — the throwing arm (right) raises as arm → 1
    const ImU32 stick = hex("#7a4a24");
    ctx.beginPath();
    ctx.moveTo(-midR * 0.6f, midCY);
    ctx.lineTo(-midR * 1.7f, midCY - 4 * s);
    ctx.moveTo(-midR * 1.3f, midCY - 2 * s);
    ctx.lineTo(-midR * 1.6f, midCY - 12 * s);
    ctx.stroke(stick, 2.6f * s, true);
    // right arm swings up with the throw
    const float swing = m.arm * (kPi * 0.75f);
    const float ax = midR * 0.6f;
    const float ex = ax + std::cos(-0.2f - swing) * midR * 1.2f;
    const float ey = midCY + std::sin(-0.2f - swing) * midR * 1.2f;
    ctx.beginPath();
    ctx.moveTo(ax, midCY);
    ctx.lineTo(ex, ey);
    ctx.stroke(stick, 2.6f * s, true);

    // buttons
    const ImU32 coal = hex("#33475b");
    for (int i = 0; i < 3; ++i) ctx.fillCircle(0, midCY - midR * 0.4f + i * midR * 0.42f, 2 * s, coal);

    // face: eyes + carrot nose + coal smile
    ctx.fillCircle(-headR * 0.38f, headCY - headR * 0.15f, 2.2f * s, coal);
    ctx.fillCircle(headR * 0.38f, headCY - headR * 0.15f, 2.2f * s, coal);
    ctx.beginPath();
    ctx.moveTo(0, headCY);
    ctx.lineTo(headR * 0.9f, headCY + 3 * s);
    ctx.lineTo(0, headCY + 6 * s);
    ctx.closePath();
    ctx.fill(hex("#ff8b3d"));
    for (int i = -2; i <= 2; ++i)
      ctx.fillCircle(i * headR * 0.28f, headCY + headR * 0.5f + std::abs(i) * 0.8f * s, 1.3f * s, coal);

    // scarf
    const ImU32 scarf = hex("#d64545");
    ctx.fillRect(-headR * 0.9f, headCY + headR * 0.75f, headR * 1.8f, 5 * s, scarf);
    ctx.fillRect(headR * 0.4f, headCY + headR * 0.75f, 6 * s, 16 * s, scarf);

    // top hat
    const ImU32 hat = hex("#2a2f38");
    ctx.fillRect(-headR * 1.05f, headCY - headR * 0.95f, headR * 2.1f, 4 * s, hat);
    ctx.fillRect(-headR * 0.62f, headCY - headR * 1.85f, headR * 1.24f, headR * 0.95f, hat);

    ctx.restore();
  }

  void drawSnowball(const Snowball& b) {
    const float x = b.sx + (b.tx - b.sx) * b.t;
    const float y = b.sy + (b.ty - b.sy) * b.t - std::sin(kPi * b.t) * SNOWBALL_ARC;
    ctx.fillRadial(x - b.r * 0.3f, y - b.r * 0.3f, b.r * 0.2f, x, y, b.r, {{0, SNOW_WHITE}, {1, SNOW_SHADE}});
  }

  // --- interaction ---------------------------------------------------------
  void splat(float x, float y) {
    for (int i = 0; i < PUFF_COUNT; ++i) {
      const float ang = rnd(0, kTau);
      const float spd = rnd(40, 220);
      puffs.push_back({x, y, std::cos(ang) * spd, std::sin(ang) * spd - 60, rnd(0.4f, 0.9f), 0.9f, rnd(1.5f, 4)});
    }
  }

  void throwSnowball(float tx, float ty) {
    // the snowman nearest the target hurls the snowball, so the throw always
    // reads as coming from a character in the scene.
    Snowman* thrower = nullptr;
    float best = 1e30f;
    for (Snowman& m : snowmen) {
      const float d = std::fabs(m.x - tx);
      if (d < best) {
        best = d;
        thrower = &m;
      }
    }
    if (!thrower) return;
    thrower->arm = 1;  // snap the arm up; it eases back down each tick
    const float s = thrower->scale;
    const float handY = groundY - 4 - (32 * s + 20 * s);  // roughly the mid-section height
    snowballs.push_back({thrower->x + 20 * s, handY, tx, ty, 0, 7 * s});
  }

  void stepFlake(Flake& p, float dt) {
    const float fall = FALL_MIN + p.depth * FALL_SPAN;
    p.wobblePhase += dt * p.wobbleSpeed;
    p.x += std::sin(p.wobblePhase) * 12 * dt;
    p.y += fall * dt;
    if (p.y > groundY) {
      p.y = rnd(-40, -10);
      p.x = rnd(0, width);
    }
  }

  // --- loop ----------------------------------------------------------------
  void tick(const SceneFrame& f) {
    if (life.needsBuild(f)) build(f.max.x - f.min.x, f.max.y - f.min.y);
    const Pointer ptr = readPointer(f, lastMouse);
    if (ptr.down) throwSnowball(ptr.pos.x, ptr.pos.y);

    const float elapsed = static_cast<float>(f.time);
    const float dt = std::min(0.05f, f.dt);
    ctx.begin(f.dl, f.min);

    // twinkling stars in the night sky (furthest back)
    ImDrawList* dl = f.dl;
    const ImVec2 o = f.min;
    // Reskin: a pale moon in its own soft halo (where the background's moon
    // glow sits), stars as sprite dots, the brightest with a little glow.
    {
      // Sits in the gap between the page title and the clock, away from text.
      const ImVec2 moon(o.x + width * 0.63f, o.y + height * 0.075f);
      scene::glow(dl, moon, 130, rgbaf(200, 216, 255, 0.2f));
      scene::glow(dl, moon, 38, rgbaf(230, 238, 255, 0.4f));
      scene::dot(dl, moon, 15, rgbaf(240, 245, 255, 0.92f));
      scene::dot(dl, ImVec2(moon.x + 5, moon.y - 2), 12.5f, rgbaf(214, 226, 248, 0.5f));  // soft terminator
    }
    for (const Star& st : stars) {
      const float tw = 0.25f + 0.55f * (0.5f + 0.5f * std::sin(elapsed * 1.6f + st.phase));
      const ImVec2 p(o.x + st.x, o.y + st.y);
      if (st.r > 1.3f) scene::glow(dl, p, st.r * 6, rgbaf(220, 232, 255, 0.25f * tw));
      scene::dot(dl, p, st.r, rgbaf(255, 255, 255, tw));
    }

    // far falling snow (behind the scenery)
    for (Flake& p : flakes) {
      if (p.depth >= 0.5f) continue;
      stepFlake(p, dt);
      scene::dot(dl, ImVec2(o.x + p.x, o.y + p.y), 1 + p.depth * 2.2f, rgbaf(255, 255, 255, 0.9f * (0.35f + p.depth * 0.5f)), 0.5f);
    }

    // a cold haze over the horizon behind the scenery
    scene::vband(dl, o.x, o.y + groundY - height * 0.25f, o.x + width, o.y + groundY, rgbaf(120, 150, 200, 0), rgbaf(120, 150, 200, 0.2f));
    drawGround(elapsed);
    if (!treeLayer.valid()) {
      Canvas& c = treeLayer.beginRecord();
      for (const Tree& t : trees) drawTreeBody(c, t);
      treeLayer.endRecordBaked(ImVec4(0, 0, width, height));
    }
    treeLayer.blit(dl, Mat2D{1, 0, 0, 1, o.x, o.y}, 1.0f);
    for (const Tree& t : trees) drawTreeLights(t, elapsed);
    for (Snowman& m : snowmen) {
      m.arm = std::max(0.0f, m.arm - dt * 2.2f);  // arm eases back to rest
      drawSnowman(m);
    }

    // near falling snow (in front of the scenery)
    for (Flake& p : flakes) {
      if (p.depth < 0.5f) continue;
      stepFlake(p, dt);
      scene::dot(dl, ImVec2(o.x + p.x, o.y + p.y), 1 + p.depth * 2.2f, rgbaf(255, 255, 255, 0.95f * (0.35f + p.depth * 0.5f)));
    }

    // snowballs in flight
    for (int i = static_cast<int>(snowballs.size()) - 1; i >= 0; --i) {
      Snowball& b = snowballs[i];
      b.t += dt / SNOWBALL_DUR;
      if (b.t >= 1) {
        splat(b.tx, b.ty);
        snowballs.erase(snowballs.begin() + i);
        continue;
      }
      drawSnowball(b);
    }

    // puff particles from splats
    for (int i = static_cast<int>(puffs.size()) - 1; i >= 0; --i) {
      Puff& p = puffs[i];
      p.life -= dt;
      if (p.life <= 0) {
        puffs.erase(puffs.begin() + i);
        continue;
      }
      p.vy += GRAVITY * dt;
      p.x += p.vx * dt;
      p.y += p.vy * dt;
      ctx.fillCircle(p.x, p.y, p.size, rgbaf(255, 255, 255, std::max(0.0f, p.life / p.maxLife)));
    }
  }
};

void drawSnow(const SceneFrame& f) {
  static Snow scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("snow", shiba::ui::themes_b::drawSnow);
