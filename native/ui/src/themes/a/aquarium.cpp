// theme/themes/aquarium.tsx: a fish tank. Fish wander, bolt away from the
// cursor and dive for food pellets dropped with a click; bubbles rise from the
// sand, weeds sway, and light rays drift across the water.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

// --- Fish behaviour tuning ---------------------------------------------------
constexpr float FLEE_RADIUS = 160;  // how close the cursor gets before a fish bolts
constexpr float FLEE_FORCE = 0.95f; // how hard a startled fish accelerates away
constexpr float WANDER_FORCE = 0.06f;  // gentle idle drift so nothing sits still
constexpr float SEEK_FORCE = 0.16f;    // pull toward a food pellet a fish has noticed
constexpr float FOOD_SENSE = 380;      // radius within which a fish smells the food
constexpr float EDGE_MARGIN = 70;      // fish start turning back this far from a wall
constexpr float EDGE_FORCE = 0.16f;
constexpr float DAMPING = 0.95f;
constexpr float CRUISE_SPEED = 1.7f;
constexpr float FLEE_SPEED = 4.6f;

// --- Scene tuning ------------------------------------------------------------
constexpr float FLOOR_HEIGHT = 64;        // sandy bottom band
constexpr float FOOD_REST_LIFETIME = 14;  // seconds a pellet lingers on the sand before it dissolves
constexpr float FOOD_FADE = 2.5f;         // seconds of fade-out at the end of the rest
constexpr float FOOD_SINK_SPEED = 1.4f;

struct FishColor {
  const char* body;
  const char* fin;
};
constexpr std::array<FishColor, 6> FISH_PALETTE = {{
    {"#ff9f43", "#ff7a1a"},  // clownfish orange
    {"#ffd24a", "#f5b400"},  // yellow tang
    {"#ff6b8b", "#ff3d6a"},  // coral pink
    {"#5ad1c4", "#2bb3a4"},  // teal
    {"#7aa8ff", "#4c7dff"},  // blue
    {"#c58bff", "#a25cff"},  // violet
}};

struct Fish {
  float x, y, vx, vy, size, maxSpeed;
  ImU32 body, fin;
  float wander, wigglePhase, fleeing;
};

struct Bubble {
  float x, y, r, speed, wobble, phase;
};

struct Food {
  float x, y, vy;
  bool resting;
  float size;
  float restAge;  // only counts up once the pellet has settled on the sand
  bool eaten;
  ImU32 color;
};

struct Weed {
  float x, height;
  int segs;
  float phase, width;
};

struct State {
  float width = 0, height = 0, floorY = 0;
  std::vector<Fish> fish;
  std::vector<Bubble> bubbles;
  std::vector<Weed> weeds;
  std::vector<Food> foods;
  FixedStep step;
} g;

Fish spawnFish() {
  const float size = rnd(11, 22);
  const FishColor& c = FISH_PALETTE[static_cast<size_t>(random() * FISH_PALETTE.size()) % FISH_PALETTE.size()];
  return Fish{rnd(0, g.width),
              rnd(g.height * 0.15f, g.floorY - 20),
              rnd(-1, 1) * CRUISE_SPEED,
              rnd(-0.4f, 0.4f),
              size,
              CRUISE_SPEED * rnd(0.75f, 1.25f),
              css(c.body),
              css(c.fin),
              rnd(0, kPi * 2),
              rnd(0, kPi * 2),
              0};
}

Bubble spawnBubble(bool fromBottom) {
  return Bubble{rnd(0, g.width), fromBottom ? g.floorY + rnd(0, 30) : rnd(0, g.height), rnd(1.5f, 5), rnd(0.4f, 1.3f), rnd(6, 18),
                rnd(0, kPi * 2)};
}

void build(float width, float height) {
  g.width = width;
  g.height = height;
  g.floorY = height - FLOOR_HEIGHT;
  const int fishCount = std::max(5, std::min(14, static_cast<int>(std::round(width / 170))));
  g.fish.clear();
  for (int i = 0; i < fishCount; ++i) g.fish.push_back(spawnFish());
  const int bubbleCount = std::max(10, std::min(40, static_cast<int>(std::round(width / 55))));
  g.bubbles.clear();
  for (int i = 0; i < bubbleCount; ++i) g.bubbles.push_back(spawnBubble(false));
  const int weedCount = std::max(3, std::min(10, static_cast<int>(std::round(width / 240))));
  g.weeds.clear();
  for (int i = 0; i < weedCount; ++i) g.weeds.push_back(Weed{rnd(20, width - 20), rnd(50, 130), 5, rnd(0, kPi * 2), rnd(7, 13)});
}

void dropFood(float clientX, float clientY) {
  // A pinch of food: a few pellets scattered around the tap point that start at
  // the cursor and sink to the sand. Cap the total so rapid clicking can't flood
  // the tank.
  const int pellets = 3 + static_cast<int>(random() * 3);
  for (int i = 0; i < pellets && g.foods.size() < 60; i++) {
    g.foods.push_back(Food{clientX + rnd(-18, 18), std::min(clientY + rnd(-10, 10), g.floorY - 4), rnd(0.2f, 0.8f), false,
                           rnd(2.2f, 3.6f), 0, false, random() > 0.5 ? css("#c98a3e") : css("#e0a85a")});
  }
}

// --- simulation ----------------------------------------------------------
void updateFish(Fish& f, float dt, float mx, float my) {
  float fx = 0, fy = 0;

  // flee the cursor
  const float dx = f.x - mx, dy = f.y - my;
  const float md = std::hypot(dx, dy);
  if (md < FLEE_RADIUS && md > 0.01f) {
    const float strength = 1 - md / FLEE_RADIUS;
    f.fleeing = strength;
    fx += (dx / md) * strength * FLEE_FORCE;
    fy += (dy / md) * strength * FLEE_FORCE;
  } else {
    f.fleeing = std::max(0.0f, f.fleeing - dt * 2);
  }

  // seek the nearest food, unless spooked
  Food* target = nullptr;
  float bestDist = FOOD_SENSE;
  if (f.fleeing < 0.35f) {
    for (Food& food : g.foods) {
      if (food.eaten) continue;
      const float d = std::hypot(food.x - f.x, food.y - f.y);
      if (d < bestDist) {
        bestDist = d;
        target = &food;
      }
    }
  }

  if (target) {
    const float gx = target->x - f.x, gy = target->y - f.y;
    float gd = std::hypot(gx, gy);
    if (gd == 0) gd = 1;
    fx += (gx / gd) * SEEK_FORCE;
    fy += (gy / gd) * SEEK_FORCE;
    if (gd < f.size + 6) target->eaten = true;  // eaten → removed next tick
  } else {
    // idle wander
    f.wander += rnd(-0.5f, 0.5f);
    fx += std::cos(f.wander) * WANDER_FORCE;
    fy += std::sin(f.wander) * WANDER_FORCE * 0.6f;
  }

  // stay inside the tank — but let a fish diving for food on the sand ignore the
  // floor "ceiling" so it can actually reach the pellet.
  const bool divingForFood = target != nullptr && target->y > g.floorY - 10;
  if (f.x < EDGE_MARGIN) fx += EDGE_FORCE * (1 - f.x / EDGE_MARGIN);
  if (f.x > g.width - EDGE_MARGIN) fx -= EDGE_FORCE * (1 - (g.width - f.x) / EDGE_MARGIN);
  if (f.y < EDGE_MARGIN) fy += EDGE_FORCE * (1 - f.y / EDGE_MARGIN);
  if (f.y > g.floorY - 10 && !divingForFood) fy -= EDGE_FORCE * 1.5f;

  f.vx += fx;
  f.vy += fy;
  f.vx *= DAMPING;
  f.vy *= DAMPING;

  const float max = f.fleeing > 0.05f ? FLEE_SPEED : f.maxSpeed;
  const float sp = std::hypot(f.vx, f.vy);
  if (sp > max) {
    f.vx = (f.vx / sp) * max;
    f.vy = (f.vy / sp) * max;
  }

  f.x += f.vx;
  f.y += f.vy;
  f.x = std::max(-30.0f, std::min(g.width + 30, f.x));
  // normally kept just above the sand, but a feeding fish may nose down into it
  const float floorLimit = divingForFood ? g.height - 8 : g.floorY - 4;
  f.y = std::max(6.0f, std::min(floorLimit, f.y));

  f.wigglePhase += 0.2f + sp * 0.14f;
}

void updateBubble(Bubble& b) {
  b.phase += 0.04f;
  b.y -= b.speed;
  b.x += std::sin(b.phase) * (b.wobble * 0.02f);
  if (b.y < -b.r) {
    b.x = rnd(0, g.width);
    b.y = g.floorY + rnd(0, 30);
    b.r = rnd(1.5f, 5);
    b.speed = rnd(0.4f, 1.3f);
  }
}

void updateFood(Food& f, float dt) {
  if (!f.resting) {
    f.vy += 0.03f;
    f.y += std::min(f.vy, FOOD_SINK_SPEED);
    if (f.y >= g.floorY + rnd(0, FLOOR_HEIGHT * 0.4f)) {
      f.y = std::min(f.y, g.height - 6);
      f.resting = true;
    }
  } else {
    // only start counting toward dissolving once it has settled
    f.restAge += dt;
  }
}

void simulateFrame(float mx, float my) {
  constexpr float dt = 1.0f / 60.0f;
  // occasionally release a fresh bubble from the sand for variety
  if (random() < 0.06 && g.bubbles.size() < 60) g.bubbles.push_back(spawnBubble(true));
  for (int i = static_cast<int>(g.foods.size()) - 1; i >= 0; i--) {
    Food& food = g.foods[i];
    if (food.eaten || food.restAge >= FOOD_REST_LIFETIME) {
      g.foods.erase(g.foods.begin() + i);
      continue;
    }
    updateFood(food, dt);
  }
  for (Fish& f : g.fish) updateFish(f, dt, mx, my);
  for (Bubble& b : g.bubbles) updateBubble(b);
}

// --- rendering ---------------------------------------------------------------
void drawRays(Painter& c, float elapsed) {
  // The TS paints these with globalCompositeOperation 'lighter' (additive).
  // ImDrawList only blends source-over, so the white is made stronger to give
  // roughly the same brightening over the tank's blues.
  constexpr float kAdditiveBoost = 2.2f;
  const int rays = 4;
  for (int i = 0; i < rays; i++) {
    const float sway = std::sin(elapsed * 0.25f + i) * 40;
    const float topX = ((i + 0.5f) / rays) * g.width + sway;
    const GradientStop2 stops[] = {{0, rgbaf(255, 255, 255, 0.10f * kAdditiveBoost)}, {1, rgbaf(255, 255, 255, 0)}};
    c.beginPath();
    c.moveTo(topX - 30, 0);
    c.lineTo(topX + 30, 0);
    c.lineTo(topX + 130, g.height);
    c.lineTo(topX + 10, g.height);
    c.closePath();
    c.fillLinear(topX, 0, topX + 60, g.height, stops);
  }
}

void drawFloor(Painter& c) {
  const GradientStop2 stops[] = {
      {0, rgbaf(214, 188, 130, 0)}, {0.4f, rgbaf(214, 188, 130, 0.45f)}, {1, rgbaf(184, 152, 96, 0.85f)}};
  c.beginPath();
  c.rect(0, g.floorY - 20, g.width, g.height - g.floorY + 20);
  c.fillLinear(0, g.floorY - 20, 0, g.height, stops);
}

void drawWeed(Painter& c, const Weed& weed, float elapsed) {
  c.beginPath();
  c.moveTo(weed.x, g.height);
  const float segLen = weed.height / weed.segs;
  for (int s = 1; s <= weed.segs; s++) {
    const float t = static_cast<float>(s) / weed.segs;
    const float bend = std::sin(elapsed * 1.1f + weed.phase + s * 0.6f) * 12 * t;
    c.lineTo(weed.x + bend, g.height - segLen * s);
  }
  c.stroke(rgbaf(46, 139, 87, 0.5f), weed.width, LineCap::Round);
}

void drawFish(Painter& c, const Fish& f) {
  const float s = f.size;
  const float angle = std::atan2(f.vy, f.vx);
  c.save();
  c.translate(f.x, f.y);
  c.rotate(angle);
  if (std::fabs(angle) > kPi / 2) c.scale(1, -1);  // keep belly down when facing left
  const float wag = std::sin(f.wigglePhase) * 0.45f;

  // tail
  c.beginPath();
  c.moveTo(-s * 0.75f, 0);
  c.lineTo(-s * 1.5f, -s * 0.55f + wag * s);
  c.lineTo(-s * 1.5f, s * 0.55f + wag * s);
  c.closePath();
  c.fill(f.fin);

  // top + bottom fins
  c.beginPath();
  c.moveTo(-s * 0.1f, -s * 0.45f);
  c.lineTo(-s * 0.5f, -s * 0.95f);
  c.lineTo(s * 0.25f, -s * 0.4f);
  c.closePath();
  c.fill(f.fin);

  // body
  c.fillEllipse(0, 0, s, s * 0.58f, 0, f.body);

  // eye
  c.fillCircle(s * 0.55f, -s * 0.12f, s * 0.16f, css("#ffffff"));
  c.fillCircle(s * 0.6f, -s * 0.12f, s * 0.08f, css("#20303a"));

  c.restore();
}

void drawBubble(Painter& c, const Bubble& b) {
  c.beginPath();
  c.arc(b.x, b.y, b.r, 0, kPi * 2);
  c.fill(rgbaf(255, 255, 255, 0.12f));
  c.stroke(rgbaf(255, 255, 255, 0.35f), 1);
  // little highlight
  c.fillCircle(b.x - b.r * 0.3f, b.y - b.r * 0.3f, b.r * 0.28f, rgbaf(255, 255, 255, 0.5f));
}

void drawFood(Painter& c, const Food& f) {
  const float remaining = FOOD_REST_LIFETIME - f.restAge;
  const float fade = remaining < FOOD_FADE ? std::max(0.0f, remaining / FOOD_FADE) : 1;
  c.fillCircle(f.x, f.y, f.size, alphaMul(f.color, fade));
}

void drawAquarium(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted) {
    g = State{};
  }
  if (f.restarted || width != g.width || height != g.height) build(width, height);

  const float mx = f.mouse.x - f.min.x, my = f.mouse.y - f.min.y;
  // The TS listens for 'click' on window with no background gating: any click
  // in the window drops food.
  if (f.mouseDown) dropFood(mx, my);

  const int steps = g.step.advance(f.dt);
  for (int i = 0; i < steps; ++i) simulateFrame(mx, my);

  const float elapsed = static_cast<float>(f.time);
  Painter c(f.dl, f.min);
  drawRays(c, elapsed);
  drawFloor(c);
  for (const Weed& w : g.weeds) drawWeed(c, w, elapsed);
  for (const Food& food : g.foods) drawFood(c, food);
  for (const Fish& fish : g.fish) drawFish(c, fish);
  for (const Bubble& b : g.bubbles) drawBubble(c, b);
}

SHIBA_THEME_SCENE("aquarium", drawAquarium);

}  // namespace
}  // namespace shiba::ui
