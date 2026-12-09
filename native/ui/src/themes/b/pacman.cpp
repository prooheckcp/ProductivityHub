// theme/themes/pacman.tsx: a playable Pac-Man-flavoured scene behind the app.
// Pac-Man chases your cursor around the screen gobbling the pellet grid, while
// four ghosts wander and loosely home in on him.
//
// Eat a big power pellet and the ghosts turn blue and bolt — catch them for
// escalating points (200 → 400 → 800 → 1600) and they drift home as a pair of
// eyes before reforming. Let a ghost touch you while it's *not* blue and you
// die: the score resets to zero and the whole pellet grid comes back. Eaten
// pellets also refill on their own after a while, so the maze never runs dry.
//
// The TypeScript advances once per animation frame; here as fixed 60 Hz steps.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "themes/common/baked_layer.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

// Reskin: the maze grid is static per size, so it is baked once (a soft neon
// line: a wide faint stroke under a thin one) and blitted as one quad. Outside
// the Pacman struct, which is reset by assignment on remount.
scene::BakedLayer g_grid;

constexpr float PELLET_GAP = 46;
constexpr float PAC_R = 14;
constexpr float PAC_SPEED = 0.14f;  // easing toward the cursor
constexpr float GHOST_R = 14;
const ImU32 GHOST_COLORS[] = {hex("#ff5252"), hex("#ff9edb"), hex("#66e0ff"), hex("#ffb852")};
const ImU32 FRIGHT_BLUE = hex("#2b3bd6");

constexpr int PELLET_POINTS = 10;
constexpr int POWER_POINTS = 50;
// Classic escalating ghost chain within a single power-pellet window.
constexpr int GHOST_POINTS[] = {200, 400, 800, 1600};

constexpr double FRIGHT_MS = 7000;
constexpr double FRIGHT_FLASH_MS = 1800;  // tail end of fright mode, ghosts flicker white
constexpr double PELLET_RESPAWN_MS = 9000;
constexpr double GHOST_REVIVE_MS = 3600;
constexpr double DEATH_MS = 950;
constexpr double SPAWN_GRACE_MS = 1300;  // brief invulnerability after respawning
// With no cursor to follow, Pac-Man would park in the middle of the screen and be
// eaten on a loop. After this much cursor silence he plays himself.
constexpr double IDLE_TAKEOVER_MS = 2200;
constexpr float FLEE_RADIUS = 210;  // how close a hunting ghost has to be to trigger a run
constexpr float HUNT_RADIUS = 300;  // how far he'll go out of his way to eat a blue ghost
constexpr float PAC_MAX_STEP = 6.6f;  // px/frame cap, so he outruns ghosts without teleporting

constexpr const char* BEST_KEY = "productivityhub.pacman.best";
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
constexpr float HUD_LEFT = 240;

struct Pellet {
  float x, y;
  bool big, eaten;
  double eatenAt, bornAt;
};
enum class GhostState { Chase, Fright, Eaten };
struct Ghost {
  float x, y, vx, vy;
  ImU32 color;
  float homeX, homeY;
  GhostState state;
  double stateAt;
};
struct Popup {
  float x, y;
  std::string text;
  double t;
};

struct Pacman {
  SceneLife life;
  FixedStep stepper;
  Canvas ctx;
  ImVec2 lastMouse{-9999, -9999};
  float width = 0, height = 0;
  std::vector<Pellet> pellets;
  std::vector<Ghost> ghosts;
  std::vector<Popup> popups;
  struct {
    float x, y, dir;
  } pac{0, 0, 0};
  ImVec2 mouse{-1, -1};
  double simNow = 0;  // ms
  int score = 0;
  int best = 0;
  double frightUntil = 0;  // timestamp when the current power-pellet window ends
  int ghostChain = 0;      // ghosts eaten during this window
  double deadAt = 0;       // timestamp of death, 0 while alive
  double spawnedAt = 0;    // timestamp of the last (re)spawn, for the grace window
  double lastMoveAt = 0;   // timestamp of the last cursor move, for the idle takeover
  bool idle = true;        // true while Pac-Man is playing himself

  void buildPellets() {
    pellets.clear();
    for (float x = PELLET_GAP; x < width - 10; x += PELLET_GAP) {
      for (float y = PELLET_GAP; y < height - 10; y += PELLET_GAP) {
        // Scatter the power pellets with a hash of the grid cell — sparse on
        // purpose, so fright mode isn't permanently up.
        const double gx = std::round(x / PELLET_GAP), gy = std::round(y / PELLET_GAP);
        const double h = std::sin(gx * 12.9898 + gy * 78.233) * 43758.5453;
        const bool big = h - std::floor(h) < 0.012;
        pellets.push_back({x, y, big, false, 0, 0});
      }
    }
  }

  void placeGhosts(double now) {
    // One home per quadrant, so revived ghosts don't bunch into a pile.
    const float homes[4][2] = {
        {width * 0.22f, height * 0.26f}, {width * 0.78f, height * 0.26f}, {width * 0.22f, height * 0.74f}, {width * 0.78f, height * 0.74f}};
    ghosts.clear();
    for (int i = 0; i < 4; ++i)
      ghosts.push_back({homes[i][0], homes[i][1], (rnd() - 0.5f) * 3, (rnd() - 0.5f) * 3, GHOST_COLORS[i], homes[i][0], homes[i][1],
                        GhostState::Chase, now});
  }

  void build(float w, float h, double now) {
    width = w;
    height = h;
    pac.x = width / 2;
    pac.y = height / 2;
    buildPellets();
    placeGhosts(now);
    spawnedAt = now;
  }

  // Where Pac-Man steers when nobody's driving: eat a blue ghost if one is worth
  // chasing, bolt if a hunting ghost is breathing down his neck, otherwise head
  // for the most attractive pellet that isn't next to a ghost.
  ImVec2 idleTarget(double now) {
    const Ghost* threat = nullptr;
    float threatDist = 1e30f;
    const Ghost* prey = nullptr;
    float preyDist = 1e30f;
    for (const Ghost& g : ghosts) {
      const float d = std::hypot(g.x - pac.x, g.y - pac.y);
      if (g.state == GhostState::Chase) {
        if (d < threatDist) {
          threatDist = d;
          threat = &g;
        }
      } else if (g.state == GhostState::Fright && d < preyDist) {
        preyDist = d;
        prey = &g;
      }
    }
    // A frightened ghost in range is worth more than any pellet.
    if (prey && preyDist < HUNT_RADIUS && now < frightUntil) return ImVec2(prey->x, prey->y);

    float bx = width / 2, by = height / 2, bestCost = 1e30f;
    for (const Pellet& p : pellets) {
      if (p.eaten) continue;
      float cost = std::hypot(p.x - pac.x, p.y - pac.y) * (p.big ? 0.4f : 1.0f);
      if (threat) {
        const float dg = std::hypot(p.x - threat->x, p.y - threat->y);
        if (dg < 140) cost += (140 - dg) * 3.5f;
      }
      if (cost < bestCost) {
        bestCost = cost;
        bx = p.x;
        by = p.y;
      }
    }
    if (threat && threatDist < FLEE_RADIUS) {
      // Run: mostly straight away from the ghost, still biased toward food.
      const float ax = pac.x - threat->x, ay = pac.y - threat->y;
      float al = std::hypot(ax, ay);
      if (al == 0) al = 1;
      bx = pac.x + ax / al * 300 + (bx - pac.x) * 0.25f;
      by = pac.y + ay / al * 300 + (by - pac.y) * 0.25f;
    }
    return ImVec2(std::max(PAC_R, std::min(width - PAC_R, bx)), std::max(PAC_R, std::min(height - PAC_R, by)));
  }

  void bank(int points, float x, float y, double now) {
    score += points;
    if (score > best) {
      best = score;
      writeBest(BEST_KEY, best);
    }
    popups.push_back({x, y, "+" + std::to_string(points), now});
  }

  // Death wipes the run: the score goes back to zero and every pellet is restored.
  void die(double now) {
    deadAt = now;
    frightUntil = 0;
    ghostChain = 0;
  }

  void respawn(double now) {
    deadAt = 0;
    score = 0;
    for (Pellet& p : pellets) {
      p.eaten = false;
      p.eatenAt = 0;
      p.bornAt = now;
    }
    pac.x = width / 2;
    pac.y = height / 2;
    mouse = ImVec2(-1, -1);
    placeGhosts(now);
    spawnedAt = now;
    popups.clear();
  }

  // One animation frame of game logic.
  void update(double now) {
    // pellets — eaten ones quietly fade back in after a while
    for (Pellet& p : pellets)
      if (p.eaten && now - p.eatenAt > PELLET_RESPAWN_MS) {
        p.eaten = false;
        p.eatenAt = 0;
        p.bornAt = now;
      }

    // Pac stays put through the death animation, then the run restarts.
    if (deadAt > 0) {
      if (now - deadAt > DEATH_MS) respawn(now);
    } else {
      // The cursor drives whenever it's being moved; go idle after a pause.
      const bool autoplay = mouse.x < 0 || now - lastMoveAt > IDLE_TAKEOVER_MS;
      const ImVec2 aim = autoplay ? idleTarget(now) : mouse;
      const float dx = aim.x - pac.x, dy = aim.y - pac.y;
      if (std::hypot(dx, dy) > 2) pac.dir = std::atan2(dy, dx);
      // Ease toward the target, but capped.
      float sx = dx * PAC_SPEED, sy = dy * PAC_SPEED;
      const float sl = std::hypot(sx, sy);
      if (sl > PAC_MAX_STEP) {
        sx = sx / sl * PAC_MAX_STEP;
        sy = sy / sl * PAC_MAX_STEP;
      }
      pac.x += sx;
      pac.y += sy;
      idle = autoplay;

      // eat pellets
      for (Pellet& p : pellets) {
        if (p.eaten || std::hypot(p.x - pac.x, p.y - pac.y) >= PAC_R + 2) continue;
        p.eaten = true;
        p.eatenAt = now;
        if (p.big) {
          bank(POWER_POINTS, p.x, p.y, now);
          frightUntil = now + FRIGHT_MS;
          ghostChain = 0;
          // Everything that's still on the board turns and runs.
          for (Ghost& g : ghosts)
            if (g.state == GhostState::Chase) {
              g.state = GhostState::Fright;
              g.stateAt = now;
              g.vx *= -1;
              g.vy *= -1;
            }
        } else {
          score += PELLET_POINTS;
          if (score > best) {
            best = score;
            writeBest(BEST_KEY, best);
          }
        }
      }
    }

    // Read fright state *after* the eating pass.
    const bool frightened = now < frightUntil;
    // Fright expired: anything still blue goes back on the hunt.
    if (!frightened) {
      for (Ghost& g : ghosts)
        if (g.state == GhostState::Fright) {
          g.state = GhostState::Chase;
          g.stateAt = now;
        }
      ghostChain = 0;
    }

    // ghosts wander + loosely home; frightened ones flee, devoured ones make for
    // their corner and reform there
    for (Ghost& g : ghosts) {
      if (g.state == GhostState::Eaten) {
        const float dx = g.homeX - g.x, dy = g.homeY - g.y;
        float d = std::hypot(dx, dy);
        if (d == 0) d = 1;
        g.vx = dx / d * 6;
        g.vy = dy / d * 6;
        g.x += g.vx;
        g.y += g.vy;
        if (d < 12 || now - g.stateAt > GHOST_REVIVE_MS) {
          g.x = g.homeX;
          g.y = g.homeY;
          // A revived ghost ALWAYS comes back hunting, never edible again — even
          // if the power pellet is still running (no camping the ghost house).
          g.state = GhostState::Chase;
          g.stateAt = now;
          g.vx = (rnd() - 0.5f) * 3;
          g.vy = (rnd() - 0.5f) * 3;
        }
      } else {
        // Frightened ghosts get the same homing term with the sign flipped.
        const float pull = g.state == GhostState::Fright ? -0.0007f : 0.0006f;
        g.vx += (pac.x - g.x) * pull + (rnd() - 0.5f) * 0.3f;
        g.vy += (pac.y - g.y) * pull + (rnd() - 0.5f) * 0.3f;
        // A weak pull back toward centre keeps frightened ghosts circulating.
        if (g.state == GhostState::Fright) {
          g.vx += (width / 2 - g.x) * 0.00025f;
          g.vy += (height / 2 - g.y) * 0.00025f;
        }
        const float sp = std::hypot(g.vx, g.vy);
        const float max = g.state == GhostState::Fright ? 1.7f : 2.6f;
        if (sp > max) {
          g.vx = g.vx / sp * max;
          g.vy = g.vy / sp * max;
        }
        g.x += g.vx;
        g.y += g.vy;
        if (g.x < GHOST_R || g.x > width - GHOST_R) g.vx *= -1;
        if (g.y < GHOST_R || g.y > height - GHOST_R) g.vy *= -1;
        g.x = std::max(GHOST_R, std::min(width - GHOST_R, g.x));
        g.y = std::max(GHOST_R, std::min(height - GHOST_R, g.y));

        // contact
        if (deadAt == 0 && std::hypot(g.x - pac.x, g.y - pac.y) < PAC_R + GHOST_R - 6) {
          if (g.state == GhostState::Fright) {
            const int points = GHOST_POINTS[std::min(ghostChain, 3)];
            ghostChain += 1;
            bank(points, g.x, g.y, now);
            g.state = GhostState::Eaten;
            g.stateAt = now;
          } else if (now - spawnedAt > SPAWN_GRACE_MS) {
            die(now);
          }
        }
      }
    }
    popups.erase(std::remove_if(popups.begin(), popups.end(), [&](const Popup& p) { return now - p.t >= 800; }), popups.end());
  }

  void drawGhost(const Ghost& g, double now, bool flashing) {
    const float r = GHOST_R;
    const float bottom = g.y + r - 2;
    const float tm = static_cast<float>(now);
    if (g.state != GhostState::Eaten) {
      // Body: dome plus a wavy skirt. Blue while frightened, flickering white as
      // the power pellet runs out.
      const ImU32 body = g.state == GhostState::Fright
                             ? (flashing && static_cast<long long>(now / 150) % 2 == 0 ? hex("#f2f4ff") : FRIGHT_BLUE)
                             : g.color;
      ctx.beginPath();
      ctx.arc(g.x, g.y - 2, r, kPi, 0);
      ctx.lineTo(g.x + r, bottom);
      for (int i = 0; i < 3; ++i) {
        const float step = r * 2 / 3;
        ctx.lineTo(g.x + r - step * i - step / 2, bottom - 5 * (std::sin(tm / 160 + i) > 0 ? 1.0f : 0.3f));
        ctx.lineTo(g.x + r - step * (i + 1), bottom);
      }
      ctx.closePath();
      ctx.fill(body);
    }
    if (g.state == GhostState::Fright) {
      // Scared face: flat white eyes and a zig-zag mouth.
      const ImU32 white = hex("#f2f4ff");
      ctx.fillCircle(g.x - 5, g.y - 5, 3, white);
      ctx.fillCircle(g.x + 5, g.y - 5, 3, white);
      ctx.beginPath();
      for (int i = 0; i <= 4; ++i) {
        const float zx = g.x - 7 + i * 3.5f;
        const float zy = g.y + 4 + (i % 2 == 0 ? 0 : 3);
        if (i == 0) ctx.moveTo(zx, zy);
        else ctx.lineTo(zx, zy);
      }
      ctx.stroke(white, 1.6f);
      return;
    }
    // Eyes — for a live ghost these look where it's heading; a devoured ghost is
    // nothing *but* eyes, floating back to its corner.
    float len = std::hypot(g.vx, g.vy);
    if (len == 0) len = 1;
    const float lookX = g.vx / len * 2, lookY = g.vy / len * 2;
    ctx.fillCircle(g.x - 5, g.y - 4, 4, IM_COL32_WHITE);
    ctx.fillCircle(g.x + 5, g.y - 4, 4, IM_COL32_WHITE);
    const ImU32 pupil = hex("#22267b");
    ctx.fillCircle(g.x - 5 + lookX, g.y - 4 + lookY, 2, pupil);
    ctx.fillCircle(g.x + 5 + lookX, g.y - 4 + lookY, 2, pupil);
  }

  void drawHud(double now) {
    const ImU32 dim = rgbaf(255, 225, 26, 0.55f), bright = rgbaf(255, 225, 26, 0.9f);
    ctx.text("SCORE", HUD_LEFT, 28, 13, 700, dim, 0.0f);
    ctx.text("BEST", width - 24, 28, 13, 700, dim, 1.0f);
    ctx.text(padNumber(score, 5), HUD_LEFT, 52, 22, 700, bright, 0.0f);
    ctx.text(padNumber(best, 5), width - 24, 52, 22, 700, bright, 1.0f);
    // Say who's driving, and how to take the wheel.
    ctx.text(idle ? "◉ AUTO — move the cursor to steer" : "◉ YOU", HUD_LEFT + 110, 28, 11, 700, rgbaf(255, 225, 26, 0.45f), 0.0f);
    // While a power pellet is active, a draining bar shows how long the ghosts
    // stay edible.
    const double remaining = frightUntil - now;
    if (remaining > 0) {
      const float w = 150;
      const float t = static_cast<float>(std::max(0.0, std::min(1.0, remaining / FRIGHT_MS)));
      ctx.fillRect(HUD_LEFT, 62, w, 5, rgbaf(43, 59, 214, 0.35f));
      ctx.fillRect(HUD_LEFT, 62, w * t, 5, rgbaf(120, 170, 255, 0.9f));
    }
    if (deadAt > 0) ctx.text("GAME OVER", (HUD_LEFT + width) / 2, height * 0.5f, 20, 700, rgbaf(255, 120, 120, 0.85f), 0.5f);
  }

  void draw(double now) {
    const float tm = static_cast<float>(now);
    ImDrawList* dl = ctx.drawList();
    const ImVec2 o = ctx.matrix().apply(0, 0);
    // faint maze grid for flavour (baked neon lines)
    g_grid.draw(dl, o, width, height, 1.0f, [&](scene::Painter& p) {
      const float w = width, h = height;
      for (int pass = 0; pass < 2; ++pass) {
        const ImU32 col = pass == 0 ? rgbaf(80, 110, 255, 0.05f) : rgbaf(110, 140, 255, 0.10f);
        const float lw = pass == 0 ? 5.0f : 1.0f;
        for (float x = PELLET_GAP; x < w; x += PELLET_GAP) p.strokeLine(x, 0, x, h, col, lw);
        for (float y = PELLET_GAP; y < h; y += PELLET_GAP) p.strokeLine(0, y, w, y, col, lw);
      }
    });
    // pellets; a pellet that just came back pops in rather than blinking on.
    // Sprite dots (one quad each); power pellets glow.
    for (const Pellet& p : pellets) {
      if (p.eaten) continue;
      const float age = p.bornAt > 0 ? static_cast<float>(std::min(1.0, (now - p.bornAt) / 250)) : 1.0f;
      const ImVec2 c(o.x + p.x, o.y + p.y);
      if (p.big) {
        const float r = (5 + std::sin(tm / 200)) * age;
        scene::glow(dl, c, r * 4.5f, rgbaf(255, 214, 140, 0.30f * age));
        scene::dot(dl, c, r, hex("#ffe4a3"));
      } else {
        scene::dot(dl, c, 2.0f * age, hex("#ffd98a"));
      }
    }

    const bool frightened = now < frightUntil;
    const bool flashing = frightened && frightUntil - now < FRIGHT_FLASH_MS;
    // Soft coloured light under each ghost and around Pac-Man.
    for (const Ghost& g : ghosts) {
      if (g.state == GhostState::Eaten) continue;
      const ImU32 c = g.state == GhostState::Fright ? hex("#5a6bff") : g.color;
      scene::glow(dl, ImVec2(o.x + g.x, o.y + g.y), GHOST_R * 3.2f, mulAlpha(c, 0.22f));
    }
    if (deadAt == 0) scene::glow(dl, ImVec2(o.x + pac.x, o.y + pac.y), PAC_R * 3.6f, rgbaf(255, 225, 26, 0.24f));
    for (const Ghost& g : ghosts) drawGhost(g, now, flashing);

    // pac-man — animated mouth while alive, the classic closing wedge on death
    const ImU32 yellow = hex("#ffe11a");
    if (deadAt > 0) {
      const float t = static_cast<float>(std::min(1.0, (now - deadAt) / DEATH_MS));
      const float open = t * kPi;
      ctx.globalAlpha = 1 - t * 0.7f;
      ctx.beginPath();
      ctx.moveTo(pac.x, pac.y);
      ctx.arc(pac.x, pac.y, PAC_R * (1 - t * 0.25f), -kPi / 2 + open, -kPi / 2 - open + kTau);
      ctx.closePath();
      ctx.fill(yellow);
      ctx.globalAlpha = 1;
    } else {
      const float mouth = (std::sin(tm / 90) * 0.5f + 0.5f) * 0.32f + 0.04f;
      // Blink through the post-respawn grace window.
      const bool grace = now - spawnedAt < SPAWN_GRACE_MS;
      ctx.globalAlpha = grace && static_cast<long long>(now / 120) % 2 == 0 ? 0.45f : 1.0f;
      ctx.beginPath();
      ctx.moveTo(pac.x, pac.y);
      ctx.arc(pac.x, pac.y, PAC_R, pac.dir + mouth, pac.dir - mouth + kTau);
      ctx.closePath();
      ctx.fill(yellow);
      ctx.globalAlpha = 1;
    }

    // floating score popups
    for (const Popup& p : popups) {
      const float age = static_cast<float>((now - p.t) / 800);
      if (age > 1 || age < 0) continue;
      ctx.globalAlpha = 1 - age;
      ctx.text(p.text, p.x, p.y - 12 - age * 26, 14, 700, hex("#9fd8ff"), 0.5f, Baseline::Middle);
    }
    ctx.globalAlpha = 1;
    drawHud(now);
  }

  void tick(const SceneFrame& f) {
    const bool sizeOnly = life.started && !f.restarted;
    if (life.needsBuild(f)) {
      if (!sizeOnly) {
        // Fresh mount (React remount): all state starts over.
        *this = Pacman{};
        g_grid.invalidate();
        life.needsBuild(f);
        simNow = f.time * 1000.0;
        best = readBest(BEST_KEY);
      }
      build(f.max.x - f.min.x, f.max.y - f.min.y, simNow);
    }
    // Steering is by cursor position, so the pointer only counts while it's over
    // the wallpaper. Dragging across a card or the sidebar leaves Pac-Man where he
    // was and hands him back to the autopilot.
    const Pointer ptr = readPointer(f, lastMouse);
    if (ptr.moved && ptr.overBackground) {
      mouse = ptr.pos;
      lastMoveAt = simNow;
    }
    const int n = stepper.steps(f.dt);
    for (int i = 0; i < n; ++i) {
      simNow += 1000.0 / 60.0;
      update(simNow);
    }
    ctx.begin(f.dl, f.min);
    draw(simNow);
  }
};

void drawPacman(const SceneFrame& f) {
  static Pacman scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("pacman", shiba::ui::themes_b::drawPacman);
