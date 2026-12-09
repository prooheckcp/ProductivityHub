// theme/themes/flappybird.tsx: a Flappy Bird scene behind the app that plays
// itself until you want it.
//
// On autopilot the bird aims for the middle of the next gap, flapping whenever
// its predicted position would put it below that line — so the theme is alive
// without anyone touching it. Click the wallpaper and you take the controls
// (that same click is your first flap). Crash into a pipe or the ground and the
// autopilot picks the run back up.
//
// The TS stored the best score in localStorage ('productivityhub.flappybird.best');
// here it is a one-line file of that name in the user data folder.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include "shiba/ui/app_context.hpp"
#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/baked_layer.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

constexpr float GRAVITY = 0.5f;
constexpr float FLAP = -8.5f;
constexpr float PIPE_GAP = 200;
constexpr float PIPE_W = 60;
constexpr float PIPE_SPACING = 340;
constexpr float SCROLL = 2.4f;
constexpr float BIRD_X_FRAC = 0.32f;
// Autopilot aim point inside the gap, as a fraction from the gap's top edge,
// and how far ahead it projects the bird's path before deciding to flap.
//
// AIM_FRAC is deliberately well BELOW the gap's centre. One flap adds ~72px of
// rise (FLAP² / 2·GRAVITY), so the bird always settles in a sawtooth *above*
// whatever line it aims at — roughly 50px above at the flap point and 120px
// above at the apex. Aiming at the centre put that whole sawtooth into the top
// pipe, which is why the autopilot never cleared one. Aiming low centres the
// sawtooth in the gap instead.
constexpr float AIM_FRAC = 0.82f;
constexpr float LOOKAHEAD = 6;
constexpr double CRASH_FLASH_MS = 420;
constexpr const char* BEST_KEY = "productivityhub.flappybird.best";
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
constexpr float HUD_LEFT = 240;
constexpr float groundH = 70;

struct Pipe {
  float x, gapY;
  bool scored;
};

struct State {
  float width = 0, height = 0;
  float birdY = 0, vel = 0, rot = 0;
  std::vector<Pipe> pipes;
  int score = 0, best = 0;
  float groundX = 0;
  float wingPhase = 0;
  // True while the bird is flying itself. Flipped off by a click, back on by a crash.
  bool autoPilot = true;
  double crashedAt = 0;
  double nowMs = 0;
  FixedStep step;
  // Reskin: parallax backdrop. Distance scrolled (px, wrapped).
  float scrollPx = 0;
} g;

// Baked backdrop strips (outside State: BakedLayer can't be reassigned).
scene::BakedLayer g_cityTile, g_bushTile;

std::string bestPath() { return app().userDataDir.empty() ? std::string() : app().userDataDir + "/" + BEST_KEY; }

int readBest() {
  const std::string path = bestPath();
  if (path.empty()) return 0;
  std::ifstream in(path);
  int v = 0;
  if (in >> v) return std::max(0, v);
  return 0;
}

void writeBest(int value) {
  // A decorative best score isn't worth surfacing a storage failure for.
  const std::string path = bestPath();
  if (path.empty()) return;
  std::ofstream out(path, std::ios::trunc);
  out << value;
}

Pipe spawnPipe(float x) {
  const float margin = 90;
  const float gapY = margin + static_cast<float>(random()) * (g.height - groundH - PIPE_GAP - margin * 2);
  return Pipe{x, gapY, false};
}

void reset() {
  g.birdY = g.height / 2;
  g.vel = 0;
  g.score = 0;
  g.pipes.clear();
  float x = g.width + 120;
  for (int i = 0; i < 4; i++) {
    g.pipes.push_back(spawnPipe(x));
    x += PIPE_SPACING;
  }
}

// A crash always hands the bird back to the autopilot, so the scene keeps
// running whether or not anyone is watching.
void crash(double now) {
  g.crashedAt = now;
  g.autoPilot = true;
  reset();
}

void flap() { g.vel = FLAP; }

// Aim for the middle of the next gap the bird hasn't cleared yet, and flap
// when the projected path would drop below it.
void autopilot(float birdX) {
  float target = g.height * 0.45f;
  float nearest = std::numeric_limits<float>::infinity();
  for (const Pipe& p : g.pipes) {
    const float edge = p.x + PIPE_W;
    if (edge < birdX - 10) continue;
    const float dist = p.x - birdX;
    if (dist < nearest) {
      nearest = dist;
      target = p.gapY + PIPE_GAP * AIM_FRAC;
    }
  }
  // Never let it scrape the floor or ceiling while lining up a gap.
  target = std::min(target, g.height - groundH - 80);
  target = std::max(target, 60.0f);
  const float predicted = g.birdY + g.vel * LOOKAHEAD;
  if (predicted > target && g.vel > -4) flap();
}

// One requestAnimationFrame of the TS tick(), minus the drawing.
void simulateFrame() {
  g.nowMs += 1000.0 / 60.0;
  const float birdX = g.width * BIRD_X_FRAC;
  if (g.autoPilot) autopilot(birdX);

  bool crashed = false;
  for (Pipe& p : g.pipes) {
    p.x -= SCROLL;
    const float topH = p.gapY;
    const float botY = p.gapY + PIPE_GAP;
    if (birdX + 14 > p.x && birdX - 14 < p.x + PIPE_W && (g.birdY - 12 < topH || g.birdY + 12 > botY)) crashed = true;
    if (!p.scored && p.x + PIPE_W < birdX) {
      p.scored = true;
      g.score += 1;
      // Track the record live rather than only on crash, so a long clean
      // run doesn't sit next to "BEST 0".
      if (g.score > g.best) {
        g.best = g.score;
        writeBest(g.best);
      }
    }
  }
  std::erase_if(g.pipes, [](const Pipe& p) { return !(p.x > -PIPE_W - 12); });
  if (!g.pipes.empty() && g.pipes.back().x < g.width - PIPE_SPACING) g.pipes.push_back(spawnPipe(g.pipes.back().x + PIPE_SPACING));

  // bird physics
  g.vel += GRAVITY;
  g.birdY += g.vel;
  g.rot = std::max(-0.5f, std::min(1.2f, g.vel / 12));
  if (g.birdY > g.height - groundH - 12) crashed = true;
  if (g.birdY < 12) {
    g.birdY = 12;
    g.vel = 0;
  }
  // Resolve the crash once, after physics.
  if (crashed) crash(g.nowMs);

  g.wingPhase += g.vel < 0 ? 0.55f : 0.22f;
  g.groundX = std::fmod(g.groundX - SCROLL, 24.0f);
  g.scrollPx = std::fmod(g.scrollPx + SCROLL, 96000.0f);  // a multiple of every tile width
}

// The bird, drawn rather than typed: body, belly, tail, a wing that beats on
// `wingPhase`, eye and beak.
void drawBird(Painter& c, float x, float y, float angle) {
  const float r = 13;  // body radius
  c.save();
  c.translate(x, y);
  c.rotate(angle);

  // tail, tucked behind the body
  c.beginPath();
  c.moveTo(-r * 0.6f, -r * 0.1f);
  c.lineTo(-r * 1.5f, -r * 0.5f);
  c.lineTo(-r * 1.45f, r * 0.35f);
  c.closePath();
  c.fill(css("#e8a72c"));

  // body
  c.fillEllipse(0, 0, r * 1.12f, r, 0, css("#ffd23f"));
  // paler belly
  c.fillEllipse(r * 0.1f, r * 0.34f, r * 0.72f, r * 0.46f, 0, css("#fff1b8"));

  // wing — sweeps from up-and-back to down-and-forward as it beats
  const float beat = std::sin(g.wingPhase);
  c.save();
  c.translate(-r * 0.15f, r * 0.02f);
  c.rotate(beat * 0.85f);
  c.fillEllipse(-r * 0.28f, 0, r * 0.66f, r * 0.4f, 0, css("#f0a92b"));
  c.fillEllipse(-r * 0.34f, -r * 0.08f, r * 0.44f, r * 0.2f, 0, rgbaf(255, 255, 255, 0.25f));
  c.restore();

  // eye
  c.fillCircle(r * 0.52f, -r * 0.3f, r * 0.34f, css("#ffffff"));
  c.fillCircle(r * 0.63f, -r * 0.3f, r * 0.15f, css("#20242b"));

  // beak
  c.beginPath();
  c.moveTo(r * 0.86f, -r * 0.06f);
  c.lineTo(r * 1.62f, r * 0.12f);
  c.lineTo(r * 0.86f, r * 0.34f);
  c.closePath();
  c.fill(css("#f4762a"));

  c.restore();
}

void drawHud(const SceneFrame& f) {
  const double now = g.nowMs;
  ImDrawList* dl = f.dl;
  const float ox = f.min.x, oy = f.min.y;
  const SceneFont bold = sceneFont(platform::FontRole::Mono, 700);
  // score, big and centered in the content area like the original
  const float midX = (HUD_LEFT + g.width) / 2;
  fillText(dl, bold, 34, ox + midX, oy + 58, rgbaf(255, 255, 255, 0.9f), std::to_string(g.score), 0);
  fillText(dl, bold, 12, ox + midX, oy + 78, rgbaf(13, 59, 46, 0.6f), "BEST " + std::to_string(g.best), 0);

  // A badge saying who's flying — and how to take over.
  if (g.autoPilot) {
    const float pulse = 0.5f + 0.3f * static_cast<float>(std::sin(now / 400));
    fillText(dl, bold, 12, ox + HUD_LEFT, oy + 34, rgbaf(13, 59, 46, pulse), "\xE2\x97\x89 AUTOPILOT \xE2\x80\x94 click to take over");
  } else {
    fillText(dl, bold, 12, ox + HUD_LEFT, oy + 34, rgbaf(13, 59, 46, 0.7f), "\xE2\x97\x89 MANUAL \xE2\x80\x94 click to flap");
  }

  // A quick white flash on impact so a crash reads as an event.
  if (g.crashedAt != 0 && now - g.crashedAt < CRASH_FLASH_MS)
    dl->AddRectFilled(f.min, f.max, rgbaf(255, 255, 255, 0.28f * static_cast<float>(1 - (now - g.crashedAt) / CRASH_FLASH_MS)));
}

// ---- parallax backdrop (reskin) -------------------------------------------------
constexpr float kTileW = 480;

// Each tile is a strip kTileW wide whose bottom edge sits `below` px under the
// ground line; the builders draw with the ground line at y = top.
constexpr float kCityTop = 130, kCityBelow = 0;  // buildings up to 120 px tall
constexpr float kBushTop = 40, kBushBelow = 54;   // ellipses reach 38 px up, 50 down

void buildCity(Painter& c, float groundY) {
  SeededRng rng(0xF1A9u);
  float x = 0;
  while (x < kTileW) {
    const float w = 26 + rng.f() * 26, h = 40 + rng.f() * 80;
    const float bw = std::min(w, kTileW - x);
    c.fillRect(x, groundY - h, bw, h, rgbaf(170, 224, 218, 0.85f));
    c.fillRect(x, groundY - h, bw, 4, rgbaf(220, 246, 240, 0.8f));  // sunlit roofline
    for (float wy = groundY - h + 12; wy < groundY - 10; wy += 14)  // a column of windows
      c.fillRect(x + bw * 0.5f - 3, wy, 6, 6, rgbaf(140, 205, 200, 0.85f));
    x += w + 2;
  }
}

void buildBushes(Painter& c, float groundY) {
  SeededRng rng(0xB054u);
  // Wrap the ellipses that cross the tile edges so neighbouring tiles join up.
  for (float x = 0; x < kTileW; x += 34 + rng.f() * 20) {
    const float r = 22 + rng.f() * 22;
    for (float dx : {-kTileW, 0.0f, kTileW}) {
      const float cx = x + dx;
      if (cx + r * 1.2f < 0 || cx - r * 1.2f > kTileW) continue;
      c.fillEllipse(cx, groundY + 6, r * 1.2f, r, 0, css("#86d06a"));
      c.fillEllipse(cx - r * 0.25f, groundY + 6 - r * 0.45f, r * 0.6f, r * 0.32f, 0, rgbaf(255, 255, 255, 0.16f));
    }
  }
}

void drawTiled(scene::BakedLayer& tile, ImDrawList* dl, ImVec2 o, float width, float height, float offset, float top,
               float below, void (*build)(Painter&, float)) {
  const float groundY = height - groundH;
  const float shift = std::fmod(offset, kTileW);
  for (float x = -shift; x < width; x += kTileW)
    tile.draw(dl, ImVec2(o.x + x, o.y + groundY - top), kTileW, top + below, 1.0f, [&](Painter& p) { build(p, top); });
}

void drawBackdrop(ImDrawList* dl, ImVec2 o, float width, float height) {
  const float groundY = height - groundH;
  // Clouds: clusters of soft discs, slowest layer.
  const float cloudOff = g.scrollPx * 0.15f;
  for (int i = 0; i < 7; ++i) {
    const float span = width + 260;
    float x = std::fmod(i * 233.0f + 60 - cloudOff, span);
    if (x < 0) x += span;
    x -= 130;
    const float y = height * (0.12f + 0.09f * std::fmod(i * 0.618f, 1.0f) * 3.0f);
    const float k = 0.8f + 0.3f * std::fmod(i * 0.37f, 1.0f);
    const ImU32 col = rgbaf(255, 255, 255, 0.55f);
    scene::dot(dl, ImVec2(o.x + x, o.y + y), 26 * k, col, 0.8f);
    scene::dot(dl, ImVec2(o.x + x + 30 * k, o.y + y - 12 * k), 30 * k, col, 0.8f);
    scene::dot(dl, ImVec2(o.x + x + 62 * k, o.y + y + 2 * k), 22 * k, col, 0.8f);
  }
  // Haze toward the horizon: distance reads paler.
  vband(dl, o.x, o.y + groundY - height * 0.32f, o.x + width, o.y + groundY, rgbaf(240, 252, 248, 0), rgbaf(240, 252, 248, 0.35f));
  drawTiled(g_cityTile, dl, o, width, height, g.scrollPx * 0.3f, kCityTop, kCityBelow, buildCity);
  drawTiled(g_bushTile, dl, o, width, height, g.scrollPx * 0.5f, kBushTop, kBushBelow, buildBushes);
}

void drawPipe(ImDrawList* dl, float x0, float y0, float x1, float y1) {
  if (y1 <= y0) return;
  // Lit from the left: a cylinder shade, a bright stripe and a dark rim.
  const ImU32 lite = css("#7fd85a"), mid = css("#5bbf3a"), dark = css("#3f9a28");
  const float w = x1 - x0;
  dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x0 + w * 0.35f, y1), mid, lite, lite, mid);
  dl->AddRectFilledMultiColor(ImVec2(x0 + w * 0.35f, y0), ImVec2(x1, y1), lite, dark, dark, lite);
  dl->AddRectFilled(ImVec2(x0 + w * 0.18f, y0), ImVec2(x0 + w * 0.26f, y1), rgbaf(255, 255, 255, 0.28f));
  dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), rgbaf(30, 80, 20, 0.45f), 0.0f, 1.0f);
}

void drawFlappyBird(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted) {
    g = State{};
    g.best = readBest();
  }
  if (f.restarted || width != g.width || height != g.height) {
    g.width = width;
    g.height = height;
    reset();
  }
  // Only a press on the wallpaper itself takes the controls — pressing a
  // button or card in the app must not yank the bird off autopilot.
  if (f.backgroundMouseDown) {
    g.autoPilot = false;  // the click that takes over is also the first flap
    flap();
  }
  const int steps = g.step.advance(f.dt);
  for (int i = 0; i < steps; ++i) simulateFrame();

  Painter c(f.dl, f.min);
  ImDrawList* dl = f.dl;
  const ImVec2 o = f.min;
  drawBackdrop(dl, o, width, height);
  for (const Pipe& p : g.pipes) {
    const float topH = p.gapY;
    const float botY = p.gapY + PIPE_GAP;
    drawPipe(dl, o.x + p.x, o.y, o.x + p.x + PIPE_W, o.y + topH);
    drawPipe(dl, o.x + p.x, o.y + topH - 22, o.x + p.x + PIPE_W + 8, o.y + topH);  // lip
    drawPipe(dl, o.x + p.x, o.y + botY, o.x + p.x + PIPE_W, o.y + height - groundH);
    drawPipe(dl, o.x + p.x - 4, o.y + botY, o.x + p.x + PIPE_W + 4, o.y + botY + 22);  // lip
  }

  drawBird(c, width * BIRD_X_FRAC, g.birdY, g.rot);

  // scrolling ground, shaded toward the bottom
  const float gy = height - groundH;
  c.fillRect(0, gy, width, groundH, css("#ded894"));
  const ImU32 stripe = css("#cfc678");
  for (float x = g.groundX; x < width; x += 24) c.fillRect(x, gy + 10, 12, groundH - 10, stripe);
  vband(dl, o.x, o.y + gy + 10, o.x + width, o.y + height, rgbaf(120, 100, 40, 0), rgbaf(120, 100, 40, 0.22f));
  c.fillRect(0, gy, width, 10, css("#77c043"));
  c.fillRect(0, gy, width, 3, css("#9be05f"));
  c.fillRect(0, gy + 10, width, 2, rgbaf(60, 110, 30, 0.35f));

  drawHud(f);
}

SHIBA_THEME_SCENE("flappybird", drawFlappyBird);

}  // namespace
}  // namespace shiba::ui
