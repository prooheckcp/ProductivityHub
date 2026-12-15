// theme/themes/spaceinvaders.tsx: a playable Space Invaders scene behind the
// app. The cannon tracks the pointer's X while it is over the wallpaper; click
// the wallpaper to fire an extra shot (it also auto-fires). Hits vaporize an
// invader, which warps back in after a few seconds, so the fleet keeps thinning
// and refilling. Clear every invader at once and you bank a wave bonus. The
// fleet bombs back; three hits and the run resets.
//
// The 👾 and 💥 emoji are drawn as vector stand-ins (colour emoji fonts are not
// available to the ImGui atlas). Game logic runs as fixed 60 Hz steps.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

constexpr int COLS = 11;
constexpr int ROWS = 4;
constexpr float ALIEN = 26;  // cell size
constexpr float GAP = 16;
constexpr float BULLET_SPEED = 7;
constexpr double AUTO_FIRE_MS = 650;
// Return fire: the fleet drops bombs from random living invaders. The interval
// tightens as their numbers thin, so a nearly-cleared wave fights hardest.
constexpr float BOMB_SPEED = 3.1f;
constexpr double BOMB_MS_MAX = 1500;
constexpr double BOMB_MS_MIN = 420;
constexpr float CANNON_HALF_W = 16;
constexpr int LIVES_START = 3;
// How long the cannon flashes (and can't be hit again) after taking a bomb.
constexpr double HIT_GRACE_MS = 1600;
constexpr double STEP_MS = 420;  // fleet march interval
// How long a vaporized invader stays gone before it warps back in.
constexpr double RESPAWN_MS = 5200;
constexpr double WARP_MS = 420;  // materialize animation length
constexpr int WAVE_BONUS = 500;
// Top rows are worth more, like the arcade original.
constexpr int ROW_POINTS[] = {30, 20, 10, 10};
constexpr const char* HI_SCORE_KEY = "productivityhub.spaceinvaders.hiscore";
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
constexpr float HUD_LEFT = 240;

// The 👾 glyph: the classic crab invader, 11 x 8 cells.
constexpr const char* INVADER[] = {
    "..X.....X..", "...X...X...", "..XXXXXXX..", ".XX.XXX.XX.", "XXXXXXXXXXX", "X.XXXXXXX.X", "X.X.....X.X", "...XX.XX...",
};

struct Alien {
  int col, row;
  bool alive;
  double deadAt, warpAt;
};
struct Bullet {
  float x, y;
};
struct Bomb {
  float x, y, wobble;
};
struct Boom {
  float x, y;
  double t;
  int points;
};
struct StarDot {
  float x, y, r;
};

struct SpaceInvaders {
  SceneLife life;
  FixedStep stepper;
  Canvas ctx;
  ImVec2 lastMouse{-9999, -9999};
  float width = 0, height = 0;
  std::vector<StarDot> stars;
  std::vector<Alien> aliens;
  std::vector<Bullet> bullets;
  std::vector<Bomb> bombs;
  std::vector<Boom> booms;
  float offsetX = 0, offsetY = 0, dir = 1;
  double lastFire = 0, lastStep = 0, lastBomb = 0;
  int lives = LIVES_START;
  double hitAt = 0;  // timestamp the cannon was last struck, 0 if never
  // The classic two-frame invader shuffle, done by squashing the sprite on
  // alternating march steps.
  int stepPhase = 0;
  int score = 0, wave = 1, hiScore = 0;
  float mouseX = -1;
  double simNow = 0;

  float fleetLeft() const { return (width - (COLS * (ALIEN + GAP) - GAP)) / 2; }
  float alienX(const Alien& a) const { return fleetLeft() + a.col * (ALIEN + GAP) + offsetX; }
  float alienY(const Alien& a) const { return 70 + a.row * (ALIEN + GAP) + offsetY; }
  float cannonY() const { return height - 46; }
  float cannonX() const { return mouseX < 0 ? width / 2 : std::max(20.0f, std::min(width - 20, mouseX)); }

  void resetFleet() {
    aliens.clear();
    for (int r = 0; r < ROWS; ++r)
      for (int c = 0; c < COLS; ++c) aliens.push_back({c, r, true, 0, 0});
    offsetX = 0;
    offsetY = 0;
    dir = 1;
  }

  void build(float w, float h, bool fresh) {
    width = w;
    height = h;
    stars.clear();
    for (int i = 0; i < 90; ++i) stars.push_back({rnd() * width, rnd() * height, rnd() * 1.4f + 0.3f});
    if (fresh || aliens.empty()) resetFleet();
  }

  void fire() { bullets.push_back({cannonX(), cannonY() - 12}); }

  // Only the frontmost invader in a column can bomb.
  void dropBomb(double now) {
    std::map<int, const Alien*> front;
    int living = 0;
    for (const Alien& a : aliens) {
      if (!a.alive) continue;
      ++living;
      auto it = front.find(a.col);
      if (it == front.end() || a.row > it->second->row) front[a.col] = &a;
    }
    if (living == 0) return;
    std::vector<const Alien*> shooters;
    for (auto& [c, a] : front) shooters.push_back(a);
    const Alien* a = shooters[std::min(shooters.size() - 1, static_cast<size_t>(rnd() * shooters.size()))];
    bombs.push_back({alienX(*a) + ALIEN / 2, alienY(*a) + ALIEN, rnd() * kTau});
    // Thin ranks fire faster: full fleet ≈ BOMB_MS_MAX, last few ≈ BOMB_MS_MIN.
    const double pressure = 1.0 - static_cast<double>(living) / (COLS * ROWS);
    lastBomb = now + (BOMB_MS_MAX - (BOMB_MS_MAX - BOMB_MS_MIN) * pressure) * (0.6 + rnd() * 0.8);
  }

  void takeHit(double now, float x, float y) {
    hitAt = now;
    lives -= 1;
    booms.push_back({x, y, now, 0});
    if (lives <= 0) {
      // Wiped out: fresh fleet, fresh lives, score back to zero.
      lives = LIVES_START;
      score = 0;
      wave = 1;
      bombs.clear();
      resetFleet();
    }
  }

  void bankScore(int points) {
    score += points;
    if (score > hiScore) {
      hiScore = score;
      writeBest(HI_SCORE_KEY, hiScore);
    }
  }

  void step(double now) {
    // Warp back in anything that's been gone long enough.
    for (Alien& a : aliens)
      if (!a.alive && now - a.deadAt > RESPAWN_MS) {
        a.alive = true;
        a.warpAt = now;
      }
    // March the fleet in discrete steps for that classic stutter.
    if (now - lastStep > STEP_MS) {
      lastStep = now;
      stepPhase ^= 1;
      offsetX += dir * 14;
      float minX = 1e30f, maxX = -1e30f, maxY = -1e30f;
      bool any = false;
      for (const Alien& a : aliens) {
        if (!a.alive) continue;
        any = true;
        const float ax = alienX(a);
        minX = std::min(minX, ax);
        maxX = std::max(maxX, ax + ALIEN);
        maxY = std::max(maxY, alienY(a));
      }
      if (any) {
        if (maxX > width - 20 || minX < 20) {
          dir *= -1;
          offsetY += 18;
        }
        // The fleet made it to the cannon line — regroup at the top.
        if (maxY > height - 120) {
          offsetX = 0;
          offsetY = 0;
          dir = 1;
        }
      }
    }
    // Vaporizing the whole fleet between respawns earns a wave bonus and drops a
    // fresh formation in immediately.
    if (!aliens.empty() && std::none_of(aliens.begin(), aliens.end(), [](const Alien& a) { return a.alive; })) {
      wave += 1;
      bankScore(WAVE_BONUS);
      resetFleet();
      for (Alien& a : aliens) a.warpAt = now;
    }
    if (now - lastFire > AUTO_FIRE_MS) {
      lastFire = now;
      fire();
    }
    if (now > lastBomb) dropBomb(now);

    // bullets
    for (Bullet& b : bullets) {
      b.y -= BULLET_SPEED;
      for (Alien& a : aliens) {
        if (!a.alive) continue;
        const float ax = alienX(a), ay = alienY(a);
        if (b.x > ax && b.x < ax + ALIEN && b.y > ay && b.y < ay + ALIEN) {
          const int points = ROW_POINTS[a.row];
          a.alive = false;
          a.deadAt = now;
          a.warpAt = 0;
          b.y = -100;
          bankScore(points);
          booms.push_back({ax + ALIEN / 2, ay + ALIEN / 2, now, points});
          break;
        }
      }
    }
    bullets.erase(std::remove_if(bullets.begin(), bullets.end(), [](const Bullet& b) { return b.y <= -20; }), bullets.end());
    booms.erase(std::remove_if(booms.begin(), booms.end(), [&](const Boom& b) { return now - b.t >= 620; }), booms.end());

    // incoming bombs; grace after a hit stops one burst eating every life.
    const float cx = cannonX(), cy = cannonY();
    const bool invulnerable = hitAt > 0 && now - hitAt < HIT_GRACE_MS;
    for (Bomb& b : bombs) {
      b.y += BOMB_SPEED;
      b.wobble += 0.3f;
      const float bx = b.x + std::sin(b.wobble) * 2.5f;
      if (!invulnerable && b.y > cy - 14 && b.y < cy + 12 && std::fabs(bx - cx) < CANNON_HALF_W) {
        b.y = height + 100;
        takeHit(now, cx, cy);
      }
    }
    bombs.erase(std::remove_if(bombs.begin(), bombs.end(), [&](const Bomb& b) { return b.y >= height + 20; }), bombs.end());
  }

  // 👾: purple pixel invader centred on (0,0) of the current transform.
  void drawInvader() {
    const float px = ALIEN / 11.0f;
    const float ox = -5.5f * px, oy = -4.0f * px;
    // One rectangle per horizontal run of pixels (18 instead of 46 squares).
    for (int r = 0; r < 8; ++r)
      for (int c = 0; c < 11;) {
        if (INVADER[r][c] != 'X') {
          ++c;
          continue;
        }
        int e = c;
        while (e < 11 && INVADER[r][e] == 'X') ++e;
        ctx.fillRect(ox + c * px - 0.15f, oy + r * px - 0.15f, (e - c) * px + 0.3f, px + 0.3f, hex("#9b4fd8"));
        c = e;
      }
    // eyes punched out of the head row read better with a dark fill
    ctx.fillRect(ox + 3 * px, oy + 3 * px, px, px, hex("#1a0b2e"));
    ctx.fillRect(ox + 7 * px, oy + 3 * px, px, px, hex("#1a0b2e"));
  }

  // 💥: a jagged orange/yellow burst with radius r.
  void drawBurst(float x, float y, float r) {
    auto star = [&](float outer, float inner, ImU32 col, float rot) {
      ctx.beginPath();
      for (int i = 0; i < 20; ++i) {
        const float a = rot + i * kPi / 10;
        const float rr = (i % 2 == 0 ? outer : inner) * (i % 4 == 0 ? 1.0f : 0.86f);
        if (i == 0) ctx.moveTo(x + std::cos(a) * rr, y + std::sin(a) * rr);
        else ctx.lineTo(x + std::cos(a) * rr, y + std::sin(a) * rr);
      }
      ctx.closePath();
      ctx.fill(col);
    };
    star(r, r * 0.55f, hex("#ff4d2e"), -kPi / 2);
    star(r * 0.72f, r * 0.4f, hex("#ff9f1c"), -kPi / 2 + 0.16f);
    star(r * 0.45f, r * 0.25f, hex("#ffe14d"), -kPi / 2);
  }

  void drawHud() {
    const ImU32 dim = rgbaf(138, 255, 193, 0.55f), bright = rgbaf(138, 255, 193, 0.9f);
    ctx.text("SCORE", HUD_LEFT, 28, 13, 700, dim);
    ctx.text("WAVE " + std::to_string(wave), HUD_LEFT + 130, 28, 13, 700, dim);
    ctx.text("HI-SCORE", width - 24, 28, 13, 700, dim, 1.0f);
    // Remaining cannons, drawn as little tick marks after the wave counter.
    for (int i = 0; i < lives; ++i) {
      const float lx = HUD_LEFT + 210 + i * 16;
      ctx.beginPath();
      ctx.moveTo(lx + 5, 18);
      ctx.lineTo(lx, 29);
      ctx.lineTo(lx + 10, 29);
      ctx.closePath();
      ctx.fill(rgbaf(94, 234, 212, 0.85f));
    }
    ctx.text(padNumber(score, 5), HUD_LEFT, 52, 22, 700, bright);
    ctx.text(padNumber(hiScore, 5), width - 24, 52, 22, 700, bright, 1.0f);
    // Thin scanline rule under the readout, like the arcade bezel.
    ctx.beginPath();
    ctx.moveTo(HUD_LEFT, 62);
    ctx.lineTo(width - 24, 62);
    ctx.stroke(rgbaf(138, 255, 193, 0.18f), 1);
  }

  void draw(double now) {
    const float tm = static_cast<float>(now);
    ImDrawList* dl = ctx.drawList();
    const ImVec2 o = ctx.matrix().apply(0, 0);
    // starfield (reskin): drifting down at a speed set by size, so the big near
    // stars slide past the small far ones (parallax); sprite dots, the
    // brightest with a halo.
    for (const StarDot& s : stars) {
      const float tw = 0.3f + 0.5f * std::fabs(std::sin(tm / 900 + s.x));
      const float speed = 0.004f + s.r * 0.006f;  // px per ms
      float y = std::fmod(s.y + tm * speed, height);
      const ImVec2 p(o.x + s.x, o.y + y);
      if (s.r > 1.35f) scene::glow(dl, p, s.r * 7, rgbaf(200, 210, 255, 0.18f * tw));
      scene::dot(dl, p, s.r, rgbaf(255, 255, 255, 0.5f * tw));
    }
    // neon underglow for the fleet
    for (const Alien& a : aliens) {
      if (!a.alive) continue;
      const float warp = a.warpAt > 0 ? static_cast<float>(std::min(1.0, (now - a.warpAt) / WARP_MS)) : 1.0f;
      scene::glow(dl, ImVec2(o.x + alienX(a) + ALIEN / 2, o.y + alienY(a) + ALIEN / 2), ALIEN * 1.4f, rgbaf(155, 79, 216, 0.22f * warp));
    }

    // aliens — one sprite throughout, animated by squash and warp-in scale
    const float squash = stepPhase == 0 ? 1.0f : 0.88f;
    for (const Alien& a : aliens) {
      if (!a.alive) continue;
      const float warp = a.warpAt > 0 ? static_cast<float>(std::min(1.0, (now - a.warpAt) / WARP_MS)) : 1.0f;
      ctx.save();
      ctx.translate(alienX(a) + ALIEN / 2, alienY(a) + ALIEN / 2);
      // Warping in: overshoot slightly then settle, fading up from nothing.
      const float pop = warp < 1 ? 0.3f + 0.85f * warp + std::sin(warp * kPi) * 0.25f : 1.0f;
      ctx.scale(pop, pop * squash);
      ctx.globalAlpha = std::max(0.0f, warp);
      drawInvader();
      ctx.restore();
    }

    // bullets
    for (const Bullet& b : bullets) {
      scene::glowEllipse(dl, ImVec2(o.x + b.x, o.y + b.y + 8), 6, 18, rgbaf(138, 255, 193, 0.45f));
      ctx.fillRect(b.x - 1.5f, b.y, 3, 12, hex("#c8ffe2"));
    }

    // explosions, with the points earned floating up out of them
    for (const Boom& boom : booms) {
      const float age = static_cast<float>((now - boom.t) / 620);
      if (age > 1 || age < 0) continue;
      ctx.globalAlpha = 1 - age;
      // a flash of light that blooms and fades with the burst
      scene::glow(dl, ImVec2(o.x + boom.x, o.y + boom.y), ALIEN * (2.2f + age * 1.5f), rgbaf(255, 150, 60, 0.5f * (1 - age) * (1 - age)));
      drawBurst(boom.x, boom.y, ALIEN * (1 + std::min(age, 0.4f)) * 0.45f);
      // Cannon hits reuse this list with points 0 — no score popup for those.
      if (boom.points > 0)
        ctx.text("+" + std::to_string(boom.points), boom.x, boom.y - 20 - age * 22, 13, 700, hex("#8affc1"), 0.5f, Baseline::Middle);
    }
    ctx.globalAlpha = 1;

    // incoming bombs — a zig-zagging bolt, distinct from the cannon's tracer
    for (const Bomb& b : bombs) {
      const float bx = b.x + std::sin(b.wobble) * 2.5f;
      scene::glow(dl, ImVec2(o.x + bx, o.y + b.y - 6), 16, rgbaf(255, 107, 139, 0.35f));
      ctx.beginPath();
      ctx.moveTo(bx, b.y);
      ctx.lineTo(bx + std::cos(b.wobble) * 3, b.y - 6);
      ctx.lineTo(bx, b.y - 12);
      ctx.stroke(hex("#ff6b8b"), 2.5f, true);
    }

    // The cannon blinks while it's rebuilding after a hit.
    const float cx = cannonX(), cy = cannonY();
    const bool invulnerable = hitAt > 0 && now - hitAt < HIT_GRACE_MS;
    ctx.globalAlpha = invulnerable && static_cast<long long>(now / 110) % 2 == 0 ? 0.35f : 1.0f;
    scene::glowEllipse(dl, ImVec2(o.x + cx, o.y + cy + 2), 46, 22, rgbaf(94, 234, 212, 0.25f * ctx.globalAlpha));
    ctx.beginPath();
    ctx.moveTo(cx, cy - 14);
    ctx.lineTo(cx - 16, cy + 8);
    ctx.lineTo(cx + 16, cy + 8);
    ctx.closePath();
    ctx.fill(hex("#5eead4"));
    ctx.fillRect(cx - 3, cy - 20, 6, 8, hex("#5eead4"));
    ctx.globalAlpha = 1;
    drawHud();
  }

  void tick(const SceneFrame& f) {
    const bool sizeOnly = life.started && !f.restarted;
    if (life.needsBuild(f)) {
      if (!sizeOnly) {
        // Fresh mount (React remount): all state starts over.
        *this = SpaceInvaders{};
        life.needsBuild(f);
        simNow = f.time * 1000.0;
        hiScore = readBest(HI_SCORE_KEY);
      }
      build(f.max.x - f.min.x, f.max.y - f.min.y, !sizeOnly);
    }
    const Pointer ptr = readPointer(f, lastMouse);
    // The cannon only tracks the pointer while it's over the wallpaper, so
    // reaching for a button in the app doesn't drag the cannon along.
    if (ptr.moved && ptr.overBackground) mouseX = ptr.pos.x;
    // A click on a real button must not fire the cannon.
    if (ptr.backgroundDown) fire();
    const int n = stepper.steps(f.dt);
    for (int i = 0; i < n; ++i) {
      simNow += 1000.0 / 60.0;
      step(simNow);
    }
    ctx.begin(f.dl, f.min);
    draw(simNow);
  }
};

void drawSpaceInvaders(const SceneFrame& f) {
  static SpaceInvaders scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("spaceinvaders", shiba::ui::themes_b::drawSpaceInvaders);
