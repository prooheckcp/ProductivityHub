// theme/themes/platformer.tsx ("Pixel Quest"): a playable pixel-art platformer
// behind the app. The hero auto-runs forever across procedurally generated
// terrain — click the wallpaper to jump over the gaps and grab coins. Fall in a
// pit and you respawn on the next solid ground.
//
// The world comes from deterministic per-tile hashes, so it's stable as it
// scrolls and needs no stored level: a smooth two-octave height field, biome
// zones that repaint the tiles and swap the props, and gaps that occasionally
// widen to two tiles. Behind it sit sun, clouds, mountains and hills on parallax
// layers, plus birds crossing the sky. Logic runs as fixed 60 Hz steps.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

constexpr float TILE = 52;
constexpr float SCROLL = 3;
constexpr float GRAVITY = 0.72f;
constexpr float JUMP = -13.8f;
constexpr float HERO_FRAC = 0.28f;
constexpr float HERO_H = 40;
// Terrain height field: LEVELS steps of STEP px above the base line.
constexpr float STEP = 32;
constexpr int LEVELS = 3;
// Tiles per biome zone.
constexpr int ZONE = 26;

// --- jump feel (frames): coyote time, a jump buffer, and a release cut ---
constexpr int COYOTE_FRAMES = 7;
constexpr int BUFFER_FRAMES = 9;
constexpr float RELEASE_CUT = -4.5f;   // vy is clamped to this when the button comes up
constexpr float RISE_GRAVITY = 0.85f;  // gravity multiplier while rising with the button held
constexpr float APEX_GRAVITY = 0.85f;  // extra float right at the top of the arc
// With nobody clicking, the hero jumps for himself after this long.
constexpr double IDLE_TAKEOVER_MS = 2500;
// How close (px) the hero gets to a pit's edge before the auto-jump fires.
constexpr float AUTO_JUMP_LEAD = 26;

constexpr const char* BEST_KEY = "productivityhub.platformer.best";
// The sidebar is an opaque 220px column, so HUD content starts clear of it.
constexpr float HUD_LEFT = 240;

enum class Biome { Grass, Desert, Stone, Snow };
struct Palette {
  ImU32 cap, capShade, body, bodyShade, hill;
};
const Palette PALETTES[] = {
    {hex("#6ab04c"), hex("#4e8c37"), hex("#8d5a2b"), hex("#6f4520"), rgbaf(90, 160, 90, 0.38f)},     // grass
    {hex("#e6c377"), hex("#cba659"), hex("#c99a4e"), hex("#a87c39"), rgbaf(214, 180, 120, 0.38f)},   // desert
    {hex("#8d9099"), hex("#6f737c"), hex("#5c6068"), hex("#474b52"), rgbaf(120, 128, 142, 0.38f)},   // stone
    {hex("#eaf4ff"), hex("#c8dcf0"), hex("#9fb3c8"), hex("#7d92a8"), rgbaf(180, 205, 230, 0.42f)},   // snow
};
const char* const BIOME_NAMES[] = {"GRASS", "DESERT", "STONE", "SNOW"};

// Deterministic per-tile pseudo-randoms: an integer avalanche hash (a sin-based
// hash correlates neighbouring tiles and clusters the pits).
float hrand(int i, int salt) {
  uint32_t h = static_cast<uint32_t>(i) * 374761393u + static_cast<uint32_t>(salt) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return static_cast<float>(h / 4294967296.0);
}

int floorDiv(int a, int b) { return static_cast<int>(std::floor(static_cast<double>(a) / b)); }

Biome biomeOf(int i) {
  const float r = hrand(floorDiv(i, ZONE), 21);
  if (r < 0.44f) return Biome::Grass;
  if (r < 0.66f) return Biome::Desert;
  if (r < 0.85f) return Biome::Stone;
  return Biome::Snow;
}

// Two smooth octaves quantized into steps: the level changes by at most one
// step between adjacent tiles, so the terrain rolls.
int terrainLevel(int i) {
  const double h = std::sin(i * 0.11) * 0.6 + std::sin(i * 0.037 + 2.1) * 0.4;
  return static_cast<int>(std::floor((h + 1) / 2 * LEVELS + 0.5));
}

constexpr float GAP_CHANCE = 0.13f;

bool gapStartsAt(int i) {
  // A gap may begin here only if none of the three previous tiles began one —
  // that guarantees at least a 2-tile landing platform after a widened pit.
  return i >= 6 && hrand(i, 1) < GAP_CHANCE && hrand(i - 1, 1) >= GAP_CHANCE && hrand(i - 2, 1) >= GAP_CHANCE &&
         hrand(i - 3, 1) >= GAP_CHANCE;
}

bool isGap(int i) {
  if (i < 6) return false;
  if (gapStartsAt(i)) return true;
  // Second tile of a widened, two-tile pit — only when the far bank isn't higher
  // than the near one, so the longer jump always stays makeable.
  return gapStartsAt(i - 1) && hrand(i - 1, 4) < 0.26f && terrainLevel(i + 1) <= terrainLevel(i - 2);
}

struct Bird {
  float x, y, scale, speed, flap, flapRate;
};
struct CoinPopup {
  float x, y;
  double t;
};

struct Platformer {
  SceneLife life;
  FixedStep stepper;
  Canvas ctx;
  ImVec2 lastMouse{-9999, -9999};
  float width = 0, height = 0;
  float offset = 0, baseY = 0;
  struct {
    float y, vy;
    bool onGround;
  } hero{0, 0, true};
  // Rendered separately from the physics Y so stepping up onto a higher plateau
  // eases instead of teleporting.
  float renderY = 0;
  std::set<int> collected;
  int coins = 0, best = 0;
  // Distance is measured from the start of the current run.
  float runStart = 0;
  std::vector<Bird> birds;
  std::vector<CoinPopup> popups;
  double fellAt = 0;
  double simNow = 0;
  // jump input state
  int coyote = 0, jumpBuffer = 0;
  bool holding = false;
  double lastClickAt = -1e9;  // (performance.now() is large in the browser: autoplay from the start)
  bool autoPlay = true;  // true while the hero is jumping for himself

  // Surface Y for a tile, or NaN for a gap.
  bool surfaceY(int i, float& out) const {
    if (isGap(i)) return false;
    out = baseY - terrainLevel(i) * STEP;
    return true;
  }
  float heroScreenX() const { return std::round(width * HERO_FRAC); }
  int heroTileIndex() const { return static_cast<int>(std::floor((offset + heroScreenX()) / TILE)); }
  int meters() const { return std::max(0, static_cast<int>(std::floor((offset - runStart) / 40))); }
  int score() const { return meters() + coins * 10; }

  Bird spawnBird(bool offscreen) {
    Bird b;
    b.x = offscreen ? width + 40 + rnd() * 200 : rnd() * width;
    b.y = height * (0.08f + rnd() * 0.26f);
    b.scale = 5 + rnd() * 7;
    // Birds fly against the scroll, so they cross the screen briskly.
    b.speed = 26 + rnd() * 46;
    b.flap = rnd() * kTau;
    b.flapRate = 7 + rnd() * 4;
    return b;
  }

  void build(float w, float h) {
    width = w;
    height = h;
    baseY = height - 96;
    float s;
    hero.y = (surfaceY(heroTileIndex(), s) ? s : baseY) - HERO_H;
    hero.vy = 0;
    renderY = hero.y;
    birds.clear();
    const int n = std::max(3, std::min(7, static_cast<int>(std::round(width / 280))));
    for (int i = 0; i < n; ++i) birds.push_back(spawnBird(false));
  }

  void onDown(double now) {
    jumpBuffer = BUFFER_FRAMES;
    holding = true;
    lastClickAt = now;
  }
  void onUp() {
    // Deliberately NOT gated: a release always clears `holding`.
    holding = false;
    // Cut the climb short so a quick tap is a small hop.
    if (hero.vy < RELEASE_CUT) hero.vy = RELEASE_CUT;
  }

  // Idle play: take off just before the lip of the next pit, holding for a
  // full-height jump. Uses the same jump buffer as a real click.
  void autoJump() {
    if (!hero.onGround) return;
    const float worldX = offset + heroScreenX();
    const int i = heroTileIndex();
    for (int k = 1; k <= 3; ++k) {
      if (!isGap(i + k)) continue;
      const float d = (i + k) * TILE - worldX;
      if (d <= AUTO_JUMP_LEAD) {
        jumpBuffer = BUFFER_FRAMES;
        holding = true;
      }
      return;
    }
  }

  void respawn(double now) {
    // Find the next solid tile ahead and drop the hero onto it.
    int i = heroTileIndex();
    int guard = 0;
    while (isGap(i) && guard++ < 200) i++;
    offset = i * TILE - heroScreenX();
    float s;
    hero.y = (surfaceY(i, s) ? s : baseY) - HERO_H;
    hero.vy = 0;
    hero.onGround = true;
    renderY = hero.y;
    fellAt = now;
    // The run ends here: bank the score, wipe the coins, start measuring again.
    if (score() > best) {
      best = score();
      writeBest(BEST_KEY, best);
    }
    coins = 0;
    collected.clear();
    runStart = offset;
  }

  // One animation frame of game logic.
  void update(double now) {
    offset += SCROLL;
    const float tm = static_cast<float>(now);
    for (Bird& b : birds) {
      b.x -= (b.speed + SCROLL * 12) * (1.0f / 60);
      b.flap += b.flapRate / 60;
      b.y += std::sin(tm / 900 + b.x * 0.01f) * 0.2f;
      if (b.x < -40) b = spawnBird(true);
    }

    // coins on the tiles and over every pit
    const int startTile = static_cast<int>(std::floor(offset / TILE)) - 1;
    const int endTile = static_cast<int>(std::ceil((offset + width) / TILE)) + 1;
    const float hx = heroScreenX();
    for (int i = startTile; i <= endTile; ++i) {
      float top;
      if (!surfaceY(i, top)) continue;
      const bool hasCoin = hrand(i, 3) < 0.14f;
      if (!hasCoin || collected.count(i)) continue;
      const float coinX = i * TILE - offset + TILE / 2;
      const float coinY = top - 42 + std::sin(tm / 200 + i) * 3;
      if (std::fabs(coinX - hx) < 22 && std::fabs(coinY - renderY) < 34) {
        collected.insert(i);
        coins += 1;
        popups.push_back({coinX, coinY, now});
      }
    }
    for (int i = startTile; i <= endTile; ++i) {
      if (!isGap(i) || collected.count(i)) continue;
      const float coinX = i * TILE - offset + TILE / 2;
      const float coinY = baseY - 96 + std::sin(tm / 220 + i) * 4;
      if (std::fabs(coinX - hx) < 24 && std::fabs(coinY - renderY) < 38) {
        collected.insert(i);
        coins += 1;
        popups.push_back({coinX, coinY, now});
      }
    }
    // Keep the collected set from growing without bound over a long session.
    if (collected.size() > 500)
      for (auto it = collected.begin(); it != collected.end();) it = *it < startTile - 40 ? collected.erase(it) : std::next(it);

    // --- jump input: coyote time + buffered press ---
    autoPlay = now - lastClickAt > IDLE_TAKEOVER_MS;
    if (autoPlay) autoJump();
    if (jumpBuffer > 0) jumpBuffer -= 1;
    if (hero.onGround) coyote = COYOTE_FRAMES;
    else if (coyote > 0) coyote -= 1;
    if (jumpBuffer > 0 && coyote > 0) {
      hero.vy = JUMP;
      hero.onGround = false;
      coyote = 0;
      jumpBuffer = 0;
    }

    // --- hero physics: lighter gravity while rising with the button held, plus
    // a touch of float at the apex.
    float g = GRAVITY;
    if (hero.vy < 0 && holding) g *= RISE_GRAVITY;
    if (std::fabs(hero.vy) < 2.4f) g *= APEX_GRAVITY;
    hero.vy += g;
    hero.y += hero.vy;
    float under;
    if (surfaceY(heroTileIndex(), under) && hero.y + HERO_H >= under && hero.vy >= 0) {
      hero.y = under - HERO_H;
      hero.vy = 0;
      hero.onGround = true;
    } else {
      hero.onGround = false;
    }
    if (hero.y > height + 80) respawn(now);

    // Ease the drawn position so stepping up a plateau looks like a stride.
    if (hero.onGround) renderY += (hero.y - renderY) * 0.45f;
    else renderY = hero.y;

    popups.erase(std::remove_if(popups.begin(), popups.end(), [&](const CoinPopup& p) { return now - p.t >= 700; }), popups.end());
    if (score() > best) {
      best = score();
      writeBest(BEST_KEY, best);
    }
  }

  // --- background layers ---------------------------------------------------
  void drawSun(float tm) {
    const float sx = width - 110, sy = 96;
    const float pulse = 1 + std::sin(tm / 1400) * 0.03f;
    // Reskin: soft light from glow sprites (a wide halo and a tighter corona).
    ImDrawList* dl = ctx.drawList();
    const ImVec2 c = ctx.matrix().apply(sx, sy);
    scene::glow(dl, c, 260 * pulse, rgbaf(255, 238, 170, 0.30f));
    scene::glow(dl, c, 110 * pulse, rgbaf(255, 246, 200, 0.75f));
    scene::dot(dl, c, 32, rgbaf(255, 250, 228, 0.97f));
  }

  // Clouds on two parallax speeds so the sky has depth.
  void drawClouds() {
    const float bands[2][4] = {{0.08f, 420, 0.09f, 0.42f}, {0.16f, 300, 0.2f, 0.7f}};  // parallax, spacing, y, alpha
    for (const auto& b : bands) {
      const float par = b[0], spacing = b[1], yFrac = b[2], alpha = b[3];
      const float shift = offset * par;
      const int start = static_cast<int>(std::floor(shift / spacing)) - 1;
      const int count = static_cast<int>(std::ceil(width / spacing)) + 3;
      for (int k = start; k < start + count; ++k) {
        const float cx = k * spacing - shift + hrand(k, 41) * spacing * 0.5f;
        const float cy = height * yFrac + hrand(k, 42) * 60;
        const float s = 14 + hrand(k, 43) * 18;
        // Reskin: soft-edged puffs (sprite quads), flat-bottomed by a second,
        // wider row so the cloud reads as one fluffy mass.
        const int puffs = 3 + static_cast<int>(hrand(k, 44) * 3);
        ImDrawList* dl = ctx.drawList();
        for (int p = 0; p < puffs; ++p) {
          const float px = cx + (p - (puffs - 1) / 2.0f) * s * 1.15f;
          const float py = cy + (p % 2 == 0 ? 0 : s * 0.3f);
          const float r = s * (0.66f + hrand(k * 7 + p, 45) * 0.5f);
          scene::dot(dl, ctx.matrix().apply(px, py - r * 0.15f), r, rgbaf(255, 255, 255, alpha * 0.9f), 0.7f);
        }
        scene::glowEllipse(dl, ctx.matrix().apply(cx, cy + s * 0.35f), s * puffs * 0.75f, s * 0.7f,
                           rgbaf(255, 255, 255, alpha * 0.55f));
      }
    }
    ctx.globalAlpha = 1;
  }

  // Distant snow-capped mountains — slowest moving solid layer.
  void drawMountains() {
    const float par = 0.2f, span = 300;
    const float shift = offset * par;
    const int start = static_cast<int>(std::floor(shift / span)) - 1;
    const float bottom = baseY - 12;
    const int end = start + static_cast<int>(std::ceil(width / span)) + 3;
    for (int k = start; k < end; ++k) {
      const float x = k * span - shift;
      const float h = 150 + hrand(k, 31) * 170;
      const float halfW = span * (0.62f + hrand(k, 32) * 0.4f);
      const float apex = bottom - h;
      ctx.beginPath();
      ctx.moveTo(x - halfW, bottom);
      ctx.lineTo(x, apex);
      ctx.lineTo(x + halfW, bottom);
      ctx.closePath();
      ctx.fill(rgbaf(108, 132, 168, 0.42f));
      // shaded lee face
      ctx.beginPath();
      ctx.moveTo(x, apex);
      ctx.lineTo(x + halfW, bottom);
      ctx.lineTo(x + halfW * 0.16f, bottom);
      ctx.closePath();
      ctx.fill(rgbaf(84, 106, 140, 0.34f));
      // snow cap
      const float capH = h * 0.24f;
      ctx.beginPath();
      ctx.moveTo(x, apex);
      ctx.lineTo(x + halfW * (capH / h), apex + capH);
      ctx.lineTo(x - halfW * (capH / h), apex + capH);
      ctx.closePath();
      ctx.fill(rgbaf(246, 251, 255, 0.7f));
    }
  }

  // Rolling hills, tinted by whatever biome is currently on screen.
  void drawHills() {
    const float par = 0.45f, span = 40;
    const float shift = offset * par;
    const float bottom = baseY + 18;
    ctx.beginPath();
    ctx.moveTo(-2, bottom);
    for (float x = -2; x <= width + span; x += span) {
      const int i = static_cast<int>(std::floor((shift + x) / span));
      // Smooth octaves, not the hash — hills should roll.
      const float h = 78 + std::sin(i * 0.13f) * 36 + std::sin(i * 0.41f + 1.7f) * 15;
      ctx.lineTo(x, bottom - h);
      ctx.lineTo(x + span, bottom - h);
    }
    ctx.lineTo(width + span, bottom);
    ctx.closePath();
    ctx.fill(PALETTES[static_cast<int>(biomeOf(heroTileIndex()))].hill);
  }

  void drawBird(const Bird& b) {
    const float s = b.scale;
    const float beat = std::sin(b.flap);
    ctx.save();
    ctx.translate(b.x, b.y);
    ctx.globalAlpha = 0.5f;
    ctx.beginPath();
    ctx.moveTo(-s, -beat * s * 0.6f);
    ctx.quadTo(-s * 0.45f, beat * s * 0.18f, 0, 0);
    ctx.quadTo(s * 0.45f, beat * s * 0.18f, s, -beat * s * 0.6f);
    ctx.stroke(hex("#3d4a5c"), std::max(1.2f, s * 0.19f), true);
    ctx.restore();
  }

  // --- terrain props: one decorative prop per eligible tile, chosen by biome ---
  void tri(float x0, float y0, float x1, float y1, float x2, float y2, ImU32 col) {
    ctx.beginPath();
    ctx.moveTo(x0, y0);
    ctx.lineTo(x1, y1);
    ctx.lineTo(x2, y2);
    ctx.closePath();
    ctx.fill(col);
  }
  void dome(float cx, float cy, float rx, float ry, ImU32 col) {
    // ellipse(..., PI, 2*PI): only the upper half, flat edge on the surface line.
    ctx.beginPath();
    ctx.ellipse(cx, cy, rx, ry, 0, kPi, kTau);
    ctx.closePath();
    ctx.fill(col);
  }

  void drawProp(Biome biome, float x, float top, float roll, int i) {
    const float cx = x + TILE / 2;
    switch (biome) {
      case Biome::Grass:
        if (roll < 0.35f) {
          // bush
          const float puffs[3][3] = {{-9, 0, 9}, {9, 0, 8}, {0, -5, 11}};
          for (const auto& p : puffs) ctx.fillCircle(cx + p[0], top - 6 + p[1], p[2], hex("#4e8c37"));
        } else if (roll < 0.7f) {
          // flower
          ctx.beginPath();
          ctx.moveTo(cx, top);
          ctx.lineTo(cx, top - 14);
          ctx.stroke(hex("#4e8c37"), 2);
          const ImU32 petal = hrand(i, 61) < 0.5f ? hex("#f2748f") : hex("#f6d34a");
          for (int p = 0; p < 5; ++p) {
            const float a = p / 5.0f * kTau;
            ctx.fillCircle(cx + std::cos(a) * 4, top - 17 + std::sin(a) * 4, 3, petal);
          }
          ctx.fillCircle(cx, top - 17, 2.2f, hex("#fff6d0"));
        } else {
          // small tree
          ctx.fillRect(cx - 3, top - 22, 6, 22, hex("#6f4520"));
          ctx.fillCircle(cx, top - 32, 15, hex("#3f8c46"));
          ctx.fillCircle(cx - 6, top - 36, 10, hex("#4fa356"));
        }
        break;
      case Biome::Desert:
        if (roll < 0.45f) {
          // cactus with one arm
          const ImU32 c = hex("#3f8f5c");
          ctx.fillRect(cx - 5, top - 40, 10, 40, c);
          ctx.fillRect(cx + 5, top - 30, 9, 7, c);
          ctx.fillRect(cx + 11, top - 38, 7, 15, c);
          ctx.fillRect(cx - 5, top - 40, 3, 40, rgbaf(255, 255, 255, 0.16f));
        } else if (roll < 0.78f) {
          // sun-bleached rock, centred ON the surface line
          dome(cx, top, 14, 9, hex("#a87c39"));
          dome(cx - 3, top, 7, 5, hex("#c99a4e"));
        } else {
          // dry shrub
          for (int k = -2; k <= 2; ++k) {
            ctx.beginPath();
            ctx.moveTo(cx, top);
            ctx.lineTo(cx + k * 6, top - 14 - std::abs(k) * -2.0f);
            ctx.stroke(hex("#9a7b42"), 2);
          }
        }
        break;
      case Biome::Stone:
        if (roll < 0.4f) {
          // boulder, resting on the surface line
          dome(cx, top, 13, 13, hex("#6f737c"));
          dome(cx - 4, top, 6, 6, hex("#878b95"));
        } else if (roll < 0.74f) {
          // crystal spire
          tri(cx, top - 30, cx + 8, top, cx - 8, top, rgbaf(140, 200, 240, 0.75f));
          tri(cx, top - 30, cx, top, cx - 8, top, rgbaf(220, 245, 255, 0.6f));
        } else {
          // mushroom
          ctx.fillRect(cx - 3, top - 13, 6, 13, hex("#e8e2d4"));
          dome(cx, top - 13, 10, 10, hex("#c8524a"));
        }
        break;
      case Biome::Snow:
        if (roll < 0.5f) {
          // snow-laden pine
          ctx.fillRect(cx - 3, top - 12, 6, 12, hex("#5a4630"));
          for (int t = 0; t < 3; ++t) {
            const float ty = top - 14 - t * 11;
            const float hw = 15.0f - t * 4;
            tri(cx, ty - 15, cx + hw, ty, cx - hw, ty, hex("#2f6b48"));
            tri(cx, ty - 15, cx - hw, ty, cx - hw * 0.35f, ty, rgbaf(240, 250, 255, 0.75f));
          }
        } else if (roll < 0.8f) {
          // snow mound, sitting on the surface line
          dome(cx, top, 17, 11, rgbaf(240, 250, 255, 0.9f));
        } else {
          // ice shards
          const float shards[3][2] = {{-7, 16}, {2, 24}, {9, 13}};
          for (const auto& sh : shards)
            tri(cx + sh[0], top - sh[1], cx + sh[0] + 4, top, cx + sh[0] - 4, top, rgbaf(180, 225, 245, 0.8f));
        }
        break;
    }
  }

  void drawCoin(float cx, float cy) {
    scene::glow(ctx.drawList(), ctx.matrix().apply(cx, cy), 26, rgbaf(255, 214, 90, 0.32f));
    ctx.fillCircle(cx, cy, 9, hex("#ffd54a"));
    ctx.fillCircle(cx - 2.5f, cy - 3, 3, rgbaf(255, 248, 210, 0.7f));  // glint
    ctx.fillRect(cx - 2, cy - 5, 4, 10, hex("#e0a92e"));
  }

  void drawHud(double now) {
    const float boxW = 268, boxH = 52, x = HUD_LEFT, y = 18;
    ctx.beginPath();
    ctx.roundRect(x, y, boxW, boxH, 10);
    ctx.fill(rgbaf(12, 32, 48, 0.28f));
    ctx.stroke(rgbaf(255, 255, 255, 0.25f), 1);

    const ImU32 label = rgbaf(255, 255, 255, 0.6f);
    ctx.text("SCORE", x + 14, y + 16, 11, 700, label, 0, Baseline::Middle);
    ctx.text("COINS", x + 108, y + 16, 11, 700, label, 0, Baseline::Middle);
    ctx.text("BEST", x + 194, y + 16, 11, 700, label, 0, Baseline::Middle);
    ctx.text(padNumber(std::min(9999, score()), 4), x + 14, y + 34, 19, 700, rgbaf(255, 255, 255, 0.95f), 0, Baseline::Middle);
    ctx.text(std::to_string(coins), x + 122, y + 34, 19, 700, rgbaf(255, 255, 255, 0.95f), 0, Baseline::Middle);
    ctx.text(padNumber(best, 4), x + 194, y + 34, 19, 700, rgbaf(255, 255, 255, 0.7f), 0, Baseline::Middle);
    // little coin glyph next to the coin count
    ctx.fillCircle(x + 112, y + 34, 6, hex("#ffd54a"));

    // Biome label, so a zone change reads as going somewhere new.
    const std::string line = std::string(BIOME_NAMES[static_cast<int>(biomeOf(heroTileIndex()))]) + "  ·  " +
                             std::to_string(meters()) + "m  ·  " + (autoPlay ? "AUTO — click to jump" : "YOU");
    ctx.text(line, x + 14, y + boxH + 14, 11, 700, rgbaf(255, 255, 255, 0.5f), 0, Baseline::Middle);

    if (fellAt > 0 && now - fellAt < 700)
      ctx.text("OOF", heroScreenX(), baseY - 150, 16, 700,
               rgbaf(255, 170, 170, static_cast<float>(0.9 * (1 - (now - fellAt) / 700))), 0.5f, Baseline::Middle);
  }

  void draw(double now) {
    const float tm = static_cast<float>(now);
    // --- background, far to near ---
    drawSun(tm);
    drawClouds();
    drawMountains();
    // Reskin: aerial perspective, haze pooling at the foot of each far layer.
    {
      ImDrawList* dl = ctx.drawList();
      const ImVec2 o = ctx.matrix().apply(0, 0);
      scene::vband(dl, o.x, o.y + baseY - 150, o.x + width, o.y + baseY - 10, rgbaf(226, 240, 255, 0), rgbaf(226, 240, 255, 0.5f));
      drawHills();
      scene::vband(dl, o.x, o.y + baseY - 70, o.x + width, o.y + baseY + 18, rgbaf(236, 248, 236, 0), rgbaf(236, 248, 236, 0.28f));
    }
    for (const Bird& b : birds) drawBird(b);

    // --- terrain ---
    const int startTile = static_cast<int>(std::floor(offset / TILE)) - 1;
    const int endTile = static_cast<int>(std::ceil((offset + width) / TILE)) + 1;
    const float hx = heroScreenX();
    for (int i = startTile; i <= endTile; ++i) {
      float top;
      if (!surfaceY(i, top)) continue;
      const float x = i * TILE - offset;
      const Palette& pal = PALETTES[static_cast<int>(biomeOf(i))];
      // surface strip + body (pixel look)
      ctx.fillRect(x, top, TILE, 12, pal.cap);
      ctx.fillRect(x, top + 10, TILE, 3, pal.capShade);
      ctx.fillRect(x, top + 12, TILE, height - top - 12, pal.body);
      // a seam on the left edge of each tile reads as blocky masonry
      ctx.fillRect(x, top + 12, 3, height - top - 12, rgbaf(0, 0, 0, 0.08f));
      // speckles so large dirt faces aren't flat
      for (int s = 0; s < 3; ++s) {
        const float sx = x + 8 + hrand(i * 3 + s, 51) * (TILE - 20);
        const float sy = top + 22 + hrand(i * 3 + s, 52) * 60;
        if (sy < height) ctx.fillRect(sx, sy, 5, 4, pal.bodyShade);
      }
      // A vertical wall where this tile steps up above its left neighbour.
      float leftTop;
      if (surfaceY(i - 1, leftTop) && leftTop > top) ctx.fillRect(x, top + 12, 6, leftTop - top, pal.bodyShade);

      // decorative prop (skipped where a coin sits, so they never overlap)
      const bool hasCoin = hrand(i, 3) < 0.14f;
      if (!hasCoin && hrand(i, 6) < 0.4f) drawProp(biomeOf(i), x, top, hrand(i, 5), i);
      if (hasCoin && !collected.count(i)) drawCoin(x + TILE / 2, top - 42 + std::sin(tm / 200 + i) * 3);
    }
    // A coin hovering over every pit, as a reward for actually jumping it.
    for (int i = startTile; i <= endTile; ++i) {
      if (!isGap(i) || collected.count(i)) continue;
      drawCoin(i * TILE - offset + TILE / 2, baseY - 96 + std::sin(tm / 220 + i) * 4);
    }

    // --- hero (pixel character) ---
    const float hy = renderY;
    const bool run = static_cast<long long>(now / 110) % 2 == 0;
    // contact shadow
    float shadowTop;
    if (surfaceY(heroTileIndex(), shadowTop)) {
      const float lift = std::max(0.0f, shadowTop - HERO_H - hy);
      ctx.globalAlpha = std::max(0.08f, 0.28f - lift / 400);
      ctx.beginPath();
      ctx.ellipse(hx, shadowTop + 2, std::max(0.0f, 14 - lift / 30), 4, 0, 0, kTau);
      ctx.fill(IM_COL32_BLACK);
      ctx.globalAlpha = 1;
    }
    ctx.fillRect(hx - 10, hy, 20, 8, hex("#e94f4f"));      // hat/cap
    ctx.fillRect(hx - 8, hy + 8, 16, 12, hex("#ffd9b0"));  // face
    ctx.fillRect(hx - 9, hy + 20, 18, 16, hex("#2f6fed")); // body
    const ImU32 legs = hex("#1b3f8f");                     // legs (2-frame run, tucked in the air)
    if (!hero.onGround) {
      ctx.fillRect(hx - 9, hy + 36, 8, 7, legs);
      ctx.fillRect(hx + 2, hy + 34, 7, 7, legs);
    } else if (run) {
      ctx.fillRect(hx - 9, hy + 36, 8, 10, legs);
      ctx.fillRect(hx + 3, hy + 36, 6, 6, legs);
    } else {
      ctx.fillRect(hx - 9, hy + 36, 7, 8, legs);
      ctx.fillRect(hx + 2, hy + 36, 7, 8, legs);
    }

    // coin pickup popups
    for (const CoinPopup& p : popups) {
      const float age = static_cast<float>((now - p.t) / 700);
      if (age > 1 || age < 0) continue;
      ctx.globalAlpha = 1 - age;
      ctx.text("+10", p.x, p.y - 14 - age * 24, 13, 700, hex("#ffe9a8"), 0.5f, Baseline::Middle);
    }
    ctx.globalAlpha = 1;
    drawHud(now);
  }

  void tick(const SceneFrame& f) {
    const bool sizeOnly = life.started && !f.restarted;
    if (life.needsBuild(f)) {
      if (!sizeOnly) {
        // Fresh mount (React remount): all state starts over.
        *this = Platformer{};
        life.needsBuild(f);
        simNow = f.time * 1000.0;
        best = readBest(BEST_KEY);
      }
      build(f.max.x - f.min.x, f.max.y - f.min.y);
    }
    // Only a press on the wallpaper counts — clicking a button in the app must
    // not make the hero jump or steal him from the autopilot.
    const Pointer ptr = readPointer(f, lastMouse);
    if (ptr.backgroundDown) onDown(simNow);
    if (!f.paused && mouseReleased()) onUp();
    const int n = stepper.steps(f.dt);
    for (int i = 0; i < n; ++i) {
      simNow += 1000.0 / 60.0;
      update(simNow);
    }
    ctx.begin(f.dl, f.min);
    draw(simNow);
  }
};

void drawPlatformer(const SceneFrame& f) {
  static Platformer scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("platformer", shiba::ui::themes_b::drawPlatformer);
