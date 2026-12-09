// theme/themes/summer.tsx: a beach under a pulsing sun — rippling sea with a
// glittering sun path, beach balls bobbing on the swell, a tide line washing
// over the sand, towels and a sandcastle with a waving flag. Tap a ball to
// whack it; it arcs up and splashes back onto the water.
#include <algorithm>
#include <cmath>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

// Horizontal fractions of the viewport used to lay the scene out.
constexpr float HORIZON = 0.42f;  // sky meets sea
constexpr float SHORE = 0.76f;    // sea meets sand
constexpr float SUN_X = 0.72f;

const ImU32 BALL_COLORS[] = {hex("#ff5a5f"), hex("#ffd23f"), hex("#3ea7ff"), hex("#37d67a"), hex("#ff8f3f"), hex("#a66bff")};

// The sidebar (220px) overlays the left of the window and hides anything drawn
// under it. Keep the balls' left wall past it so a kicked ball can't vanish.
constexpr float SIDEBAR_INSET = 236;
const ImU32 TOWEL_COLORS[3][2] = {{hex("#ff5a5f"), hex("#ffe0e1")},
                                  {hex("#3ea7ff"), hex("#dcefff")},
                                  {hex("#37d67a"), hex("#e0f7e9")}};

// Ball physics (per 60 Hz frame)
constexpr float GRAVITY = 0.45f;     // pull while airborne, above the water surface
constexpr float BUOYANCY = 0.06f;    // spring that floats a submerged ball back to the surface
constexpr float WATER_DAMP = 0.86f;  // heavy drag while in the water (splashy settle)
constexpr float AIR_DAMP = 0.99f;

struct Ball {
  // fx/fy are the resting spot as fractions of the scene; x/y/vx/vy the live
  // pixel-space physics state.
  float fx, fy, size, phase;
  float x, y, vx, vy, angle;
  float av;  // angular velocity
};

struct Summer {
  SceneLife life;
  ImVec2 lastMouse{-9999, -9999};
  FixedStep stepper;
  Canvas ctx;
  float width = 0, height = 0, horizonY = 0, shoreY = 0, sunX = 0, sunY = 0;
  double simTime = 0;
  Ball balls[3] = {{0.2f, 0.66f, 22, 0, 0, 0, 0, 0, 0, 0.01f},
                   {0.52f, 0.7f, 17, 1.6f, 0, 0, 0, 0, 0, -0.008f},
                   {0.84f, 0.64f, 19, 3.1f, 0, 0, 0, 0, 0, 0.006f}};

  void build(float w, float h) {
    width = w;
    height = h;
    horizonY = height * HORIZON;
    shoreY = height * SHORE;
    sunX = width * SUN_X;
    sunY = horizonY * 0.5f;
    // (re)seat each ball at its resting fraction of the viewport, never under the sidebar.
    for (Ball& b : balls) {
      b.x = std::max(b.fx * width, SIDEBAR_INSET + b.size + 8);
      b.y = b.fy * height;
      b.vx = 0;
      b.vy = 0;
    }
  }

  void drawSky() {
    ctx.fillRectLinear(0, 0, width, horizonY, ImVec2(0, 0), ImVec2(0, horizonY),
                       {{0, hex("#8fd4f5")}, {0.7f, hex("#c7ecff")}, {1, hex("#eafaff")}});
  }

  void drawSun(float elapsed) {
    // soft glow (reskin: glow sprites, a wide warm halo and a bright corona)
    const float pulse = 1 + std::sin(elapsed * 0.8f) * 0.03f;
    ImDrawList* dl = ctx.drawList();
    const ImVec2 c = ctx.matrix().apply(sunX, sunY);
    scene::glow(dl, c, 280 * pulse, rgbaf(255, 236, 170, 0.32f));
    scene::glow(dl, c, 105 * pulse, rgbaf(255, 244, 190, 0.85f));
    // disk
    scene::dot(dl, c, 30, hex("#fff6cc"));
    // distant islands resting on the horizon (the sea, drawn next, hides their
    // lower halves); pale with distance
    const float hz = horizonY;
    ctx.fillCircle(width * 0.18f, hz + 26, 70, rgbaf(120, 178, 170, 0.5f));
    ctx.fillCircle(width * 0.26f, hz + 34, 60, rgbaf(110, 168, 160, 0.55f));
    ctx.fillCircle(width * 0.64f, hz + 18, 40, rgbaf(140, 190, 184, 0.4f));
  }

  void drawSea() {
    ctx.fillRectLinear(0, horizonY, width, height - horizonY, ImVec2(0, horizonY), ImVec2(0, height),
                       {{0, hex("#67cdf0")}, {0.5f, hex("#1f95cf")}, {1, hex("#0a6ba6")}});
  }

  // Rippling wave lines across the sea. Rows near the shore are larger, longer
  // and brighter than the compressed ones near the horizon.
  void drawSeaWaves(float elapsed) {
    const int rows = 18;
    for (int i = 0; i < rows; ++i) {
      const float t = static_cast<float>(i) / (rows - 1);
      const float y = horizonY + (shoreY - horizonY + 24) * t;
      const float amp = 0.5f + t * t * 5;
      const float wl = 60 + t * 170;
      const float speed = 0.3f + t * 0.9f;
      const float dir = i % 2 == 0 ? 1.0f : -1.0f;
      ctx.beginPath();
      for (float x = 0; x <= width; x += 16) {
        const float yy = y + std::sin(x / wl + elapsed * speed * dir + i) * amp;
        if (x == 0) ctx.moveTo(x, yy);
        else ctx.lineTo(x, yy);
      }
      ctx.stroke(rgbaf(255, 255, 255, 0.05f + t * 0.14f), 1 + t * 1.4f);
    }
  }

  // Shimmering reflection of the sun stretching down the water.
  void drawGlitter(float elapsed) {
    for (float y = horizonY + 8; y < shoreY; y += 9) {
      const float t = (y - horizonY) / (shoreY - horizonY);
      const float spread = 8 + t * 46;
      for (int k = -2; k <= 2; ++k) {
        const float flick = 0.15f + 0.35f * std::fabs(std::sin(elapsed * 3 + y * 0.4f + k));
        const float dx = k * (spread * 0.4f) + std::sin(elapsed * 2 + y + k) * 5;
        ctx.fillRect(sunX + dx - spread * 0.12f, y, spread * 0.24f, 2, rgbaf(255, 245, 205, flick * (0.5f - 0.28f * t)));
      }
    }
  }

  // The water surface the ball floats on — its equilibrium line for buoyancy.
  float ballRestY(const Ball& b, float elapsed) const { return b.fy * height + std::sin(elapsed * 1.5f + b.phase) * 5; }

  void updateBall(Ball& b, float elapsed) {
    const float rest = ballRestY(b, elapsed);
    if (b.y < rest) {
      // airborne — a kicked ball arcs up and falls back
      b.vy += GRAVITY;
    } else {
      // submerged — buoyant spring pushes it back up, water drags it calm
      b.vy -= (b.y - rest) * BUOYANCY;
      b.vy *= WATER_DAMP;
      b.vx *= WATER_DAMP;
    }
    b.vx *= AIR_DAMP;
    b.x += b.vx;
    b.y += b.vy;
    // bounce off the side walls — left wall sits past the sidebar
    const float r = b.size;
    const float leftWall = SIDEBAR_INSET + r;
    if (b.x < leftWall) {
      b.x = leftWall;
      b.vx = std::fabs(b.vx) * 0.7f;
    } else if (b.x > width - r) {
      b.x = width - r;
      b.vx = -std::fabs(b.vx) * 0.7f;
    }
    // never let it sink below the shoreline
    if (b.y > shoreY) {
      b.y = shoreY;
      b.vy = std::min(b.vy, 0.0f);
    }
    b.angle += b.av;
    b.av *= 0.985f;
  }

  void drawBall(const Ball& b) {
    const float r = b.size;
    ctx.save();
    ctx.translate(b.x, b.y);
    // reflection on the water below (soft) and a hint of shadow
    scene::glowEllipse(ctx.drawList(), ctx.matrix().apply(0, r * 0.95f), r * 1.2f, r * 0.4f, rgbaf(255, 255, 255, 0.28f));
    scene::glowEllipse(ctx.drawList(), ctx.matrix().apply(0, r * 1.05f), r * 0.9f, r * 0.22f, rgbaf(10, 60, 100, 0.18f));

    ctx.rotate(b.angle);
    const int wedges = 6;
    for (int i = 0; i < wedges; ++i) {
      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.arc(0, 0, r, static_cast<float>(i) / wedges * kTau, static_cast<float>(i + 1) / wedges * kTau);
      ctx.closePath();
      ctx.fill(BALL_COLORS[i]);
    }
    // white hub + rim
    ctx.fillCircle(0, 0, r * 0.24f, IM_COL32_WHITE);
    ctx.beginPath();
    ctx.arc(0, 0, r, 0, kTau);
    ctx.closePath();
    ctx.stroke(rgbaf(255, 255, 255, 0.85f), 1.5f);
    // glossy highlight
    ctx.fillCircle(-r * 0.35f, -r * 0.35f, r * 0.22f, rgbaf(255, 255, 255, 0.4f));
    ctx.restore();
  }

  // Sand + the foamy waterline washing over it. The whole edge slowly advances
  // and recedes like a tide.
  void drawShore(float elapsed) {
    const float advance = std::sin(elapsed * 0.5f) * height * 0.02f;
    const float baseY = shoreY + advance;
    auto edgeY = [&](float x) {
      return baseY + std::sin(x / 190 + elapsed * 0.8f) * 9 + std::sin(x / 55 - elapsed * 1.3f) * 3;
    };
    // wet + dry sand
    ctx.beginPath();
    ctx.moveTo(0, height);
    ctx.lineTo(0, edgeY(0));
    for (float x = 0; x <= width; x += 12) ctx.lineTo(x, edgeY(x));
    ctx.lineTo(width, height);
    ctx.closePath();
    ctx.fillLinear(ImVec2(0, baseY - 20), ImVec2(0, height),
                   {{0, hex("#c7a266")}, {0.35f, hex("#e6c983")}, {1, hex("#f7e2a6")}});

    // soft wide foam, then a crisp bright crest along the edge
    auto traceEdge = [&]() {
      ctx.beginPath();
      ctx.moveTo(0, edgeY(0));
      for (float x = 0; x <= width; x += 12) ctx.lineTo(x, edgeY(x));
    };
    traceEdge();
    ctx.stroke(rgbaf(255, 255, 255, 0.35f), 14, true);
    traceEdge();
    ctx.stroke(rgbaf(255, 255, 255, 0.9f), 4, true);

    // scattered foam bubbles just onto the sand
    for (float x = 0; x < width; x += 42) {
      const float jitter = std::sin(x * 0.7f + elapsed * 2) * 4;
      const float by = edgeY(x + 20) + 10 + jitter;
      scene::dot(ctx.drawList(), ctx.matrix().apply(x + (std::sin(x) + 1) * 10, by), 2 + std::fabs(std::sin(x + elapsed)) * 2,
                 rgbaf(255, 255, 255, 0.55f));
    }
  }

  // A striped beach towel laid flat on the dry sand (a trapezoid so it reads as
  // lying down).
  void drawTowel(float cx, float cy, float w, const ImU32* colors, float tilt) {
    const float h = w * 1.45f;
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(tilt);
    // soft shadow
    ctx.beginPath();
    ctx.ellipse(0, h * 0.12f, w * 0.62f, h * 0.5f, 0, 0, kTau);
    ctx.fill(rgbaf(120, 85, 30, 0.18f));
    // towel body (top narrower than bottom for a bit of perspective)
    const float topW = w * 0.82f;
    auto halfW = [&](float y) { return (topW + (w - topW) * ((y + h / 2) / h)) / 2; };  // trapezoid half-width at y
    ctx.beginPath();
    ctx.moveTo(-topW / 2, -h / 2);
    ctx.lineTo(topW / 2, -h / 2);
    ctx.lineTo(w / 2, h / 2);
    ctx.lineTo(-w / 2, h / 2);
    ctx.closePath();
    ctx.fill(colors[0]);
    // stripes across the towel, clipped to its outline
    const int stripes = 5;
    for (int i = 0; i < stripes; ++i) {
      if (i % 2 == 0) continue;
      const float y0 = -h / 2 + static_cast<float>(i) / stripes * h, y1 = y0 + h / stripes;
      ctx.beginPath();
      ctx.moveTo(-halfW(y0), y0);
      ctx.lineTo(halfW(y0), y0);
      ctx.lineTo(halfW(y1), y1);
      ctx.lineTo(-halfW(y1), y1);
      ctx.closePath();
      ctx.fill(colors[1]);
    }
    // border
    ctx.beginPath();
    ctx.moveTo(-topW / 2, -h / 2);
    ctx.lineTo(topW / 2, -h / 2);
    ctx.lineTo(w / 2, h / 2);
    ctx.lineTo(-w / 2, h / 2);
    ctx.closePath();
    ctx.stroke(rgbaf(255, 255, 255, 0.75f), 2);
    ctx.restore();
  }

  // A little sandcastle: a battlemented keep with a fluttering flag.
  void drawSandcastle(float cx, float baseY, float w, float elapsed) {
    const float h = w * 0.9f;
    ctx.save();
    ctx.translate(cx, baseY);
    // shadow
    ctx.beginPath();
    ctx.ellipse(0, 4, w * 0.75f, w * 0.2f, 0, 0, kTau);
    ctx.fill(rgbaf(120, 85, 30, 0.16f));
    // body (trapezoid)
    const float topW = w * 0.7f;
    ctx.beginPath();
    ctx.moveTo(-w / 2, 0);
    ctx.lineTo(-topW / 2, -h);
    ctx.lineTo(topW / 2, -h);
    ctx.lineTo(w / 2, 0);
    ctx.closePath();
    ctx.fillLinear(ImVec2(0, -h), ImVec2(0, 0), {{0, hex("#e9cd8f")}, {1, hex("#c9a25f")}});
    // battlements along the top
    const int merlons = 4;
    const float mW = topW / (merlons * 2 - 1);
    for (int i = 0; i < merlons; ++i) ctx.fillRect(-topW / 2 + i * mW * 2, -h - mW, mW, mW, hex("#d8b571"));
    // door
    ctx.beginPath();
    ctx.moveTo(-w * 0.12f, 0);
    ctx.lineTo(-w * 0.12f, -h * 0.42f);
    ctx.quadTo(0, -h * 0.56f, w * 0.12f, -h * 0.42f);
    ctx.lineTo(w * 0.12f, 0);
    ctx.closePath();
    ctx.fill(rgbaf(90, 62, 28, 0.7f));
    // flag pole + waving flag
    const float poleTop = -h - mW - w * 0.5f;
    ctx.beginPath();
    ctx.moveTo(0, -h - mW);
    ctx.lineTo(0, poleTop);
    ctx.stroke(hex("#8a6b3f"), 2);
    const float wave = std::sin(elapsed * 4) * 2;
    ctx.beginPath();
    ctx.moveTo(0, poleTop);
    ctx.lineTo(w * 0.34f, poleTop + w * 0.09f + wave);
    ctx.lineTo(0, poleTop + w * 0.22f);
    ctx.closePath();
    ctx.fill(hex("#ff5a5f"));
    ctx.restore();
  }

  // Static beach props on the dry sand near the viewer, kept right of the sidebar.
  void drawBeachItems(float elapsed) {
    const float sandY = std::min(height - 26, shoreY + (height - shoreY) * 0.62f);
    const float towelW = std::max(46.0f, std::min(74.0f, width * 0.05f));
    drawTowel(SIDEBAR_INSET + 90, sandY + 6, towelW, TOWEL_COLORS[0], -0.18f);
    drawTowel(SIDEBAR_INSET + 90 + towelW * 1.7f, sandY + 18, towelW, TOWEL_COLORS[1], 0.12f);
    drawSandcastle(width * 0.8f, sandY + towelW * 0.7f, std::max(44.0f, std::min(70.0f, width * 0.05f)), elapsed);
  }

  // Tap a ball to whack it: kick it away from the tap point with an upward pop
  // and a bit of spin, so it splashes back down onto the water.
  void onClick(ImVec2 p) {
    for (Ball& b : balls) {
      const float dx = b.x - p.x, dy = b.y - p.y;
      const float d = std::hypot(dx, dy);
      if (d < b.size + 14) {
        const float nd = d > 0 ? d : 1;
        const float power = 7;
        b.vx += dx / nd * power;
        b.vy += dy / nd * power - 9;  // extra upward pop
        b.av += dx / nd * 0.25f;
      }
    }
  }

  void tick(const SceneFrame& f) {
    if (life.needsBuild(f)) {
      build(f.max.x - f.min.x, f.max.y - f.min.y);
      simTime = f.time;
    }
    const Pointer ptr = readPointer(f, lastMouse);
    if (ptr.down) onClick(ptr.pos);
    const int n = stepper.steps(f.dt);
    for (int s = 0; s < n; ++s) {
      simTime += 1.0 / 60.0;
      for (Ball& b : balls) updateBall(b, static_cast<float>(simTime));
    }

    const float elapsed = static_cast<float>(f.time);
    ctx.begin(f.dl, f.min);
    drawSky();
    drawSun(elapsed);
    drawSea();
    // haze over the far water, and a soft bloom where the sun hits the sea
    {
      ImDrawList* dl = f.dl;
      const ImVec2 o = f.min;
      scene::vband(dl, o.x, o.y + horizonY, o.x + width, o.y + horizonY + (shoreY - horizonY) * 0.35f, rgbaf(236, 250, 255, 0.45f),
                   rgbaf(236, 250, 255, 0));
      scene::glowEllipse(dl, ImVec2(o.x + sunX, o.y + horizonY + (shoreY - horizonY) * 0.4f), 60, (shoreY - horizonY) * 0.5f,
                         rgbaf(255, 244, 205, 0.22f));
    }
    drawSeaWaves(elapsed);
    drawGlitter(elapsed);
    for (const Ball& b : balls) drawBall(b);
    drawShore(elapsed);
    drawBeachItems(elapsed);
  }
};

void drawSummer(const SceneFrame& f) {
  static Summer scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("summer", shiba::ui::themes_b::drawSummer);
