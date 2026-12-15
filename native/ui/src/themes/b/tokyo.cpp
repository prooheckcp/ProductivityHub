// theme/themes/tokyo.tsx: Tokyo Tower seen straight down a Minato-ku avenue at
// night — the classic long-exposure shot, built in one-point perspective around
// a vanishing point at the end of the street: the tower stands centred on it,
// buildings recede along both kerbs, lane markings and crosswalk converge, and
// car light trails streak toward and away from the camera.
//
// The scene splits into a STATIC layer (buildings, their perspective-projected
// windows, the tower lattice, the road) recorded once per resize, and an
// ANIMATED pass: light trails, flickering windows, the tower beacon, lamp flares,
// traffic signals and neon signs.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "canvas.hpp"
#include "themes/common/scene_kit.hpp"
#include "scene_util.hpp"
#include "shiba/ui/draw.hpp"

namespace shiba::ui::themes_b {
namespace {

// ---------------------------------------------------------------------------
// Perspective. World space: x across the street (0 = centre line, ±1 ≈ kerb),
// y height above the road, z distance from the camera. p = FOCAL / (FOCAL + z).
// ---------------------------------------------------------------------------
constexpr float VP_Y = 0.6f;  // vanishing point / horizon, as a fraction of viewport height
constexpr float FOCAL = 1;
constexpr float X_SCALE = 0.55f;  // world x=1 maps to 55% of the viewport width at the camera
constexpr float Y_SCALE = 0.62f;
constexpr float Z_NEAR = 0.32f;  // nearest building; below this they'd tower absurdly
constexpr float Z_FAR = 16;

const char* const VERTICAL_SIGNS[] = {"ラーメン", "居酒屋", "カラオケ", "寿司", "喫茶", "焼肉"};
const ImU32 NEON_COLORS[] = {hex("#ff3d8b"), hex("#35e6ff"), hex("#ffd166"), hex("#6bff9e"), hex("#ff5a5a")};
// Tokyo offices skew cold white/blue after dark, flats warm amber.
const ImU32 WINDOW_COLORS[] = {hex("#ffd89b"), hex("#e8f2ff"), hex("#bcd8ff"), hex("#fff0d0"), hex("#9fc4ef")};

// Deterministic PRNG (LCG). The city must be reproducible: the static layer and
// the animated pass have to agree on exactly where every window sits.
struct Lcg {
  uint32_t state;
  explicit Lcg(uint32_t seed) : state(seed) {}
  float operator()() {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state / 4294967296.0);
  }
};
template <typename T, size_t N>
const T& pick(Lcg& rng, const T (&items)[N]) {
  return items[std::min(N - 1, static_cast<size_t>(rng() * N))];
}

struct Projection {
  float vpX, vpY, width, height;
};
float persp(float z) { return FOCAL / (FOCAL + z); }
// Screen y of the road surface at depth z.
float groundY(const Projection& p, float pp) { return p.vpY + (p.height - p.vpY) * pp; }
float screenX(const Projection& p, float worldX, float pp) { return p.vpX + worldX * pp * p.width * X_SCALE; }
// Screen y of a point `worldY` above the road at depth z.
float screenY(const Projection& p, float worldY, float pp) { return groundY(p, pp) - worldY * pp * p.height * Y_SCALE; }

struct Win {
  ImVec2 pts[4];
  ImU32 color;
  float alpha;
};
struct Wall {
  ImVec2 quad[4];  // street-facing wall, near edge first
  ImU32 fill;
  std::vector<Win> windows, flickerWindows;
  float z;  // depth of the near edge — painter's-algorithm ordering
};
struct Sign {
  float x, y, size;
  std::vector<std::string> chars;
  ImU32 color;
  float phase, flickerAt, flickerFor;
};
struct Lamp {
  float x, y, scale;
  bool warm;
};
struct Signal {
  float x, y, scale, phase;
};
struct Trail {
  float lane, z, len, speed;
  bool incoming;  // toward the camera (oncoming headlights) or away (taillights)
  float width, bright;
};
struct StarPt {
  float x, y, r, phase;
};
struct Beacon {
  float x, y, phase;
};
struct Tower {
  float x, baseY, height, halfWidth;
};

std::vector<std::string> utf8Chars(const char* s) {
  std::vector<std::string> out;
  for (const char* p = s; *p;) {
    const unsigned char c = static_cast<unsigned char>(*p);
    const int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
    out.emplace_back(p, len);
    p += len;
  }
  return out;
}

// One building: a street-facing wall from z0 to z1 along the kerb, projected into
// a quad, with its window grid projected the same way so the rows converge.
Wall buildWall(Lcg& rng, const Projection& proj, float side, float z0, float z1, float worldHeight) {
  const float kerb = 1.06f * side;
  const float p0 = persp(z0), p1 = persp(z1);
  Wall wall;
  wall.quad[0] = ImVec2(screenX(proj, kerb, p0), groundY(proj, p0));
  wall.quad[1] = ImVec2(screenX(proj, kerb, p0), screenY(proj, worldHeight, p0));
  wall.quad[2] = ImVec2(screenX(proj, kerb, p1), screenY(proj, worldHeight, p1));
  wall.quad[3] = ImVec2(screenX(proj, kerb, p1), groundY(proj, p1));
  // Facades darken with distance — aerial perspective.
  const int shade = static_cast<int>(std::round(10 + std::min(1.0f, z0 / Z_FAR) * 26));
  wall.fill = IM_COL32(shade + 4, shade + 8, shade + 24, 255);
  wall.z = z0;

  const float floorH = 0.16f;
  const float bayZ = (z1 - z0) / std::max(2.0f, std::round((z1 - z0) / 0.26f));
  for (float wy = floorH * 0.9f; wy < worldHeight - floorH * 0.4f; wy += floorH) {
    for (float wz = z0 + bayZ * 0.35f; wz < z1 - bayZ * 0.35f; wz += bayZ) {
      if (rng() > 0.62f) continue;
      const float pa = persp(wz), pb = persp(wz + bayZ * 0.55f);
      Win win;
      win.pts[0] = ImVec2(screenX(proj, kerb, pa), screenY(proj, wy, pa));
      win.pts[1] = ImVec2(screenX(proj, kerb, pb), screenY(proj, wy, pb));
      win.pts[2] = ImVec2(screenX(proj, kerb, pb), screenY(proj, wy + floorH * 0.62f, pb));
      win.pts[3] = ImVec2(screenX(proj, kerb, pa), screenY(proj, wy + floorH * 0.62f, pa));
      win.color = pick(rng, WINDOW_COLORS);
      win.alpha = 0.35f + rng() * 0.55f;
      // ~7% are held back for the animated layer, so the city has a pulse.
      if (rng() < 0.07f) wall.flickerWindows.push_back(win);
      else wall.windows.push_back(win);
    }
  }
  return wall;
}

void polygon(Canvas& c, const ImVec2* pts, int n) {
  c.beginPath();
  c.moveTo(pts[0].x, pts[0].y);
  for (int i = 1; i < n; ++i) c.lineTo(pts[i].x, pts[i].y);
  c.closePath();
}

// Tokyo Tower: legs that flare out and arch at the base, a fast taper to the big
// main observation deck, a slimmer shaft to the small upper deck, then the thin
// antenna mast above it.
void paintTower(Canvas& c, const Tower& tw) {
  const float x = tw.x, baseY = tw.baseY, height = tw.height, halfWidth = tw.halfWidth;
  auto yAt = [&](float t) { return baseY - height * t; };
  auto widthAt = [&](float t) {
    if (t >= 0.86f) return halfWidth * 0.035f;                         // antenna mast
    if (t >= 0.62f) return halfWidth * (0.16f - (t - 0.62f) * 0.36f);  // upper shaft
    return halfWidth * std::pow(std::max(0.0f, 1 - t / 0.72f), 1.55f) * 1.02f;  // flared lower body
  };
  const ImVec2 g0(0, yAt(1)), g1(0, baseY);
  const std::initializer_list<Stop> steel = {
      {0, hex("#ffd98a")}, {0.35f, hex("#ffb03a")}, {0.75f, hex("#ff8a1e")}, {1, hex("#e2560f")}};

  // Solid core first, so the lattice reads as a mass rather than a wireframe.
  c.globalAlpha = 0.32f;
  c.beginPath();
  for (int i = 0; i <= 60; ++i) {
    const float t = i / 60.0f;
    if (i == 0) c.moveTo(x - widthAt(t), yAt(t));
    else c.lineTo(x - widthAt(t), yAt(t));
  }
  for (int i = 60; i >= 0; --i) {
    const float t = i / 60.0f;
    c.lineTo(x + widthAt(t), yAt(t));
  }
  c.closePath();
  c.fillLinear(g0, g1, steel);
  c.globalAlpha = 1;

  for (int side : {-1, 1}) {
    c.beginPath();
    for (int i = 0; i <= 60; ++i) {
      const float t = i / 60.0f;
      if (i == 0) c.moveTo(x + side * widthAt(t), yAt(t));
      else c.lineTo(x + side * widthAt(t), yAt(t));
    }
    c.strokeLinear(g0, g1, steel, std::max(1.0f, height * 0.004f));
  }

  // Lattice: an X per bay plus its horizontal tie. Bays get shorter toward the
  // top, matching how the real structure's bracing tightens as it narrows.
  c.globalAlpha = 0.85f;
  const int bays = 30;
  for (int i = 0; i < bays; ++i) {
    const float t0 = static_cast<float>(i) / bays * 0.86f, t1 = static_cast<float>(i + 1) / bays * 0.86f;
    const float y0 = yAt(t0), y1 = yAt(t1), w0 = widthAt(t0), w1 = widthAt(t1);
    c.beginPath();
    c.moveTo(x - w0, y0);
    c.lineTo(x + w1, y1);
    c.moveTo(x + w0, y0);
    c.lineTo(x - w1, y1);
    c.moveTo(x - w1, y1);
    c.lineTo(x + w1, y1);
    c.strokeLinear(g0, g1, steel, std::max(0.5f, height * 0.0016f));
  }
  c.globalAlpha = 1;

  // The arch between the legs at ground level.
  c.beginPath();
  c.moveTo(x - halfWidth * 0.98f, baseY);
  c.quadTo(x, baseY - height * 0.17f, x + halfWidth * 0.98f, baseY);
  c.strokeLinear(g0, g1, steel, std::max(1.0f, height * 0.005f));

  // Observation decks.
  auto deck = [&](float t, float widthMul, float thickness, ImU32 color) {
    const float w = widthAt(t) * widthMul;
    const float y = yAt(t);
    c.fillRect(x - w, y - thickness / 2, w * 2, thickness, color);
    // Lit window band across the deck face.
    c.fillRect(x - w, y - thickness * 0.16f, w * 2, std::max(0.8f, thickness * 0.3f), rgbaf(255, 240, 200, 0.85f));
  };
  deck(0.52f, 2.1f, std::max(4.0f, height * 0.022f), hex("#ff9a2e"));
  deck(0.78f, 2.4f, std::max(2.5f, height * 0.012f), hex("#ffb457"));

  // Antenna above the top deck.
  c.beginPath();
  c.moveTo(x, yAt(0.86f));
  c.lineTo(x, yAt(1.02f));
  c.stroke(hex("#ffd08a"), std::max(1.0f, height * 0.0035f));

  // Warm bloom around the whole structure — it floods a lot of light.
  c.fillRadial(x, yAt(0.45f), 0, x, yAt(0.45f), height * 0.55f,
               {{0, rgbaf(255, 160, 60, 0.16f)}, {1, rgbaf(255, 160, 60, 0)}});
}

// A four-point starburst flare, like a street lamp shot at a small aperture.
// `color` carries its own alpha (the rgba(..., a) of the TypeScript).
void flare(Canvas& c, float x, float y, float r, ImU32 color, float alpha) {
  c.save();
  c.globalAlpha = alpha;
  // Reskin: the soft core is one glow-sprite quad instead of a radial ring mesh.
  c.glow(x, y, r * 1.1f, color);
  c.globalAlpha = alpha * 0.6f;
  const float w = std::max(0.6f, r * 0.05f);
  for (int i = 0; i < 4; ++i) {
    const float angle = kPi / 4 * i;
    const float len = i % 2 == 0 ? r * 2.6f : r * 1.5f;
    c.beginPath();
    c.moveTo(x - std::cos(angle) * len, y - std::sin(angle) * len);
    c.lineTo(x + std::cos(angle) * len, y + std::sin(angle) * len);
    c.stroke(color, w);
  }
  c.restore();
}

struct Tokyo {
  SceneLife life;
  Canvas ctx;
  Layer staticLayer;
  Projection proj{};
  std::vector<Wall> walls;
  std::vector<Sign> signs;
  std::vector<Lamp> lamps;
  std::vector<Signal> signals;
  std::vector<Trail> trails;
  std::vector<StarPt> stars;
  std::vector<Beacon> beacons;
  Tower tower{};
  std::vector<float> crosswalk;
  double lastMs = -1;

  void buildScene(float width, float height) {
    Lcg rng(0x70c1a0u ^ static_cast<uint32_t>(std::round(width) * 31) ^ static_cast<uint32_t>(std::round(height) * 17));
    proj = Projection{width * 0.5f, height * VP_Y, width, height};

    // --- Buildings down both kerbs ---
    walls.clear();
    signs.clear();
    for (float side : {-1.0f, 1.0f}) {
      float z = Z_NEAR;
      while (z < Z_FAR) {
        const float depth = 0.5f + rng() * 1.5f;
        const float z1 = z + depth;
        // Nearer blocks are the tall ones flanking the camera; further along the
        // street they settle down so the tower keeps the skyline to itself.
        const float tall = 1.5f + rng() * 1.4f;
        const float low = 0.7f + rng() * 0.7f;
        const float worldHeight = z < 3 ? tall : low + rng() * 0.5f;
        walls.push_back(buildWall(rng, proj, side, z, z1, worldHeight));
        // A little vertical signage on the closest facades, where it's legible.
        if (z < 2.6f && rng() < 0.5f) {
          const float p = persp(z + depth * 0.4f);
          Sign s;
          s.x = screenX(proj, 1.03f * side, p);
          s.y = screenY(proj, worldHeight * (0.35f + rng() * 0.3f), p);
          s.size = std::max(8.0f, 26 * p);
          s.chars = utf8Chars(pick(rng, VERTICAL_SIGNS));
          s.color = pick(rng, NEON_COLORS);
          s.phase = rng() * kTau;
          s.flickerAt = 2500 + rng() * 9000;
          s.flickerFor = 0;
          signs.push_back(std::move(s));
        }
        z = z1 + 0.06f + rng() * 0.2f;
      }
    }
    // Far walls first so nearer ones paint over them.
    std::stable_sort(walls.begin(), walls.end(), [](const Wall& a, const Wall& b) { return a.z > b.z; });

    // --- Street furniture ---
    lamps.clear();
    for (float side : {-1.0f, 1.0f})
      for (float z = 0.55f; z < 11; z *= 1.42f) {
        const float p = persp(z);
        lamps.push_back({screenX(proj, 0.95f * side, p), screenY(proj, 0.34f, p), p, rng() < 0.7f});
      }
    signals.clear();
    for (float side : {-1.0f, 1.0f})
      for (float z : {1.5f, 4.2f}) {
        const float p = persp(z);
        signals.push_back({screenX(proj, 0.86f * side, p), screenY(proj, 0.5f, p), p, rng() * 6});
      }

    // --- Traffic: left carriageway heads away (taillights), right comes toward us.
    trails.clear();
    for (int i = 0; i < 26; ++i) {
      const bool incoming = i % 2 == 0;
      const float lane = incoming ? 0.16f + rng() * 0.62f : -(0.16f + rng() * 0.62f);
      Trail t;
      t.lane = lane;
      t.z = Z_NEAR + rng() * (Z_FAR - Z_NEAR);
      t.len = 0.5f + rng() * 2.2f;
      t.speed = 0.9f + rng() * 2.2f;
      t.incoming = incoming;
      t.width = 0.6f + rng() * 0.9f;
      t.bright = 0.5f + rng() * 0.5f;
      trails.push_back(t);
    }

    stars.clear();
    for (int i = 0; i < 70; ++i) {
      StarPt s;
      s.x = rng() * width;
      s.y = rng() * height * 0.4f;
      s.r = 0.4f + rng() * 1.0f;
      s.phase = rng() * kTau;
      stars.push_back(s);
    }

    // Tower: centred on the vanishing point. 0.56 is load-bearing — higher and the
    // antenna tip projects above y=0 and gets clipped.
    const float towerHeight = height * 0.56f;
    tower = Tower{proj.vpX, proj.vpY + height * 0.02f, towerHeight, towerHeight * 0.15f};

    // Warning lights on the tallest near blocks.
    const float b0 = rng() * 6;
    const float b1 = rng() * 6;
    beacons = {{width * 0.12f, height * 0.1f, b0}, {width * 0.88f, height * 0.16f, b1}};

    // Crosswalk stripe positions, in world z, right in front of the camera.
    crosswalk = {0.1f, 0.145f, 0.195f, 0.25f, 0.315f, 0.39f};
  }

  // Everything that never moves, recorded once per resize.
  void paintStatic() {
    Canvas& c = staticLayer.beginRecord();
    const float width = proj.width, height = proj.height, vpX = proj.vpX, vpY = proj.vpY;

    // Sky glow pooling above the far end of the street.
    const ImVec4 all(0, 0, width, height);
    c.fillRadial(vpX, vpY, 0, vpX, vpY, height * 0.6f,
                 {{0, rgbaf(120, 170, 235, 0.2f)}, {0.5f, rgbaf(70, 110, 190, 0.09f)}, {1, rgbaf(70, 110, 190, 0)}}, &all);

    // Distant blocks clustered around the vanishing point, behind the tower.
    Lcg far(99);
    for (int i = 0; i < 26; ++i) {
      const float bw = width * (0.012f + far() * 0.03f);
      const float bh = height * (0.02f + far() * 0.075f);
      const float bx = vpX + (far() - 0.5f) * width * 0.62f;
      c.fillRect(bx, vpY - bh, bw, bh, hex("#0d1a35"));
      for (int w = 0; w < 5; ++w) {
        if (far() < 0.5f) continue;
        const float wx = bx + far() * bw * 0.8f;
        const float wy = vpY - bh + far() * bh * 0.85f;
        c.fillRect(wx, wy, 1.1f, 1.4f, rgbaf(190, 214, 255, 0.5f));
      }
    }

    paintTower(c, tower);

    // Road surface, as a trapezoid narrowing to the vanishing point.
    const float pNear = persp(0), pFar = persp(Z_FAR);
    const ImVec2 road[4] = {ImVec2(screenX(proj, -1.02f, pFar), groundY(proj, pFar)),
                            ImVec2(screenX(proj, 1.02f, pFar), groundY(proj, pFar)),
                            ImVec2(screenX(proj, 1.02f, pNear), groundY(proj, pNear)),
                            ImVec2(screenX(proj, -1.02f, pNear), groundY(proj, pNear))};
    polygon(c, road, 4);
    c.fillLinear(ImVec2(0, vpY), ImVec2(0, height), {{0, hex("#16203c")}, {0.4f, hex("#10152a")}, {1, hex("#0a0d1c")}});

    // Kerbs and lane markings, all converging on the vanishing point.
    for (float lx : {-1.02f, 1.02f}) {
      c.beginPath();
      c.moveTo(screenX(proj, lx, pNear), groundY(proj, pNear));
      c.lineTo(vpX, vpY);
      c.stroke(rgbaf(220, 232, 255, 0.28f), 1.2f);
    }
    // Dashed lane dividers — dash length scales with p, so they foreshorten.
    for (float lx : {-0.68f, -0.34f, 0.34f, 0.68f})
      for (float z = 0.15f; z < Z_FAR; z *= 1.26f) {
        const float pa = persp(z), pb = persp(z * 1.13f);
        c.beginPath();
        c.moveTo(screenX(proj, lx, pa), groundY(proj, pa));
        c.lineTo(screenX(proj, lx, pb), groundY(proj, pb));
        c.stroke(rgbaf(230, 238, 255, 0.34f), std::max(0.4f, 3 * pa));
      }
    // Solid centre divider.
    c.beginPath();
    c.moveTo(screenX(proj, 0, pNear), groundY(proj, pNear));
    c.lineTo(vpX, vpY);
    c.stroke(rgbaf(255, 236, 190, 0.4f), 1.4f);

    // Crosswalk in the immediate foreground.
    for (float z : crosswalk) {
      const float pa = persp(z), pb = persp(z * 1.1f);
      const ImVec2 q[4] = {ImVec2(screenX(proj, -1.0f, pa), groundY(proj, pa)), ImVec2(screenX(proj, 1.0f, pa), groundY(proj, pa)),
                           ImVec2(screenX(proj, 1.0f, pb), groundY(proj, pb)), ImVec2(screenX(proj, -1.0f, pb), groundY(proj, pb))};
      polygon(c, q, 4);
      c.fill(rgbaf(236, 244, 255, 0.72f));
    }

    // Buildings, far to near.
    for (const Wall& wall : walls) {
      polygon(c, wall.quad, 4);
      c.fill(wall.fill);
      for (const Win& win : wall.windows) {
        c.globalAlpha = win.alpha;
        polygon(c, win.pts, 4);
        c.fill(win.color);
      }
      c.globalAlpha = 1;
    }

    // Lamp posts (the glow itself is animated).
    for (const Lamp& lamp : lamps) {
      c.beginPath();
      c.moveTo(lamp.x, lamp.y);
      c.lineTo(lamp.x, groundY(proj, lamp.scale));
      c.stroke(rgbaf(150, 168, 200, 0.5f), std::max(0.6f, 3 * lamp.scale));
    }
    staticLayer.endRecordBaked(ImVec4(0, 0, width, height));
  }

  void tick(const SceneFrame& f) {
    const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
    if (life.needsBuild(f)) {
      buildScene(width, height);
      paintStatic();
      lastMs = -1;
    } else if (!staticLayer.valid()) {
      paintStatic();
    }
    const double time = f.time * 1000.0;  // the TypeScript works in rAF milliseconds
    const float dt = lastMs < 0 ? 0.0f : static_cast<float>(std::min(48.0, time - lastMs));
    lastMs = time;
    const float tm = static_cast<float>(time);

    ctx.begin(f.dl, f.min);

    // Stars sit behind the city, so they go down before the static layer.
    for (const StarPt& s : stars) {
      const float a = 0.16f + (std::sin(tm / 900 + s.phase) + 1) * 0.14f;
      scene::dot(f.dl, ImVec2(f.min.x + s.x, f.min.y + s.y), s.r, mulAlpha(hex("#dfe8ff"), a));
    }

    staticLayer.blit(f.dl, Mat2D{1, 0, 0, 1, f.min.x, f.min.y}, 1.0f);

    // --- Windows that blink ---
    for (const Wall& wall : walls)
      for (const Win& win : wall.flickerWindows) {
        const float wave = std::sin(tm / 1500 + win.pts[0].x * 0.06f + win.pts[0].y * 0.04f);
        if (wave < -0.15f) continue;
        ctx.globalAlpha = win.alpha * std::min(1.0f, wave + 0.6f);
        polygon(ctx, win.pts, 4);
        ctx.fill(win.color);
      }
    ctx.globalAlpha = 1;

    // --- Car light trails: a streak from z to z+len, so perspective narrows and
    // fades it automatically as it heads up the street.
    for (Trail& trail : trails) {
      trail.z += (trail.incoming ? -1 : 1) * trail.speed * (dt / 1000);
      if (trail.incoming && trail.z < 0.04f) {
        trail.z = Z_FAR;
        trail.lane = 0.16f + rnd() * 0.62f;
      }
      if (!trail.incoming && trail.z > Z_FAR) {
        trail.z = 0.06f;
        trail.lane = -(0.16f + rnd() * 0.62f);
      }
      const float pHead = persp(trail.z), pTail = persp(trail.z + trail.len);
      const float hx = screenX(proj, trail.lane, pHead);
      const float hy = groundY(proj, pHead) - proj.height * 0.012f * pHead;
      const float tx = screenX(proj, trail.lane, pTail);
      const float ty = groundY(proj, pTail) - proj.height * 0.012f * pTail;
      const ImU32 head = trail.incoming ? IM_COL32(255, 246, 224, 0) : IM_COL32(255, 90, 70, 0);
      const ImU32 lit = mulAlpha(head | IM_COL32_A_MASK, 0.85f * trail.bright);
      const ImVec2 t0(tx, ty), t1(hx, hy);
      ctx.beginPath();
      ctx.moveTo(tx, ty);
      ctx.lineTo(hx, hy);
      ctx.strokeLinear(t0, t1, {{0, head}, {1, lit}}, std::max(0.8f, proj.height * 0.012f * pHead * trail.width), true);
      // Softer, wider copy underneath — the bloom a long exposure picks up.
      ctx.globalAlpha = 0.3f;
      ctx.strokeLinear(t0, t1, {{0, head}, {1, lit}}, std::max(1.5f, proj.height * 0.03f * pHead * trail.width), true);
      ctx.globalAlpha = 1;
      // Bright head, only once it's close enough to resolve.
      if (pHead > 0.25f)
        flare(ctx, hx, hy, proj.height * 0.02f * pHead, trail.incoming ? rgbaf(255, 250, 230, 0.9f) : rgbaf(255, 90, 70, 0.9f),
              0.8f);
    }

    // --- Street lamps ---
    for (const Lamp& lamp : lamps) {
      const float shimmer = 0.85f + std::sin(tm / 1800 + lamp.x) * 0.08f;
      const ImU32 color = lamp.warm ? rgbaf(255, 196, 110, 0.95f) : rgbaf(215, 235, 255, 0.9f);
      // Far lamps get a plain dot rather than a full starburst.
      if (lamp.scale < 0.14f) {
        ctx.globalAlpha = shimmer * 0.5f;
        ctx.fillCircle(lamp.x, lamp.y, std::max(1.0f, proj.height * 0.02f * lamp.scale), color);
        ctx.globalAlpha = 1;
        continue;
      }
      const float lampA = std::min(1.0f, shimmer * std::max(0.35f, lamp.scale * 1.6f));
      // its reflection smeared down the wet road
      const float rr = std::max(6.0f, proj.height * 0.05f * lamp.scale);
      const float roadY = groundY(proj, lamp.scale);
      if (roadY > lamp.y)
        scene::glowEllipse(f.dl, ImVec2(f.min.x + lamp.x, f.min.y + roadY + rr * 1.5f), rr * 0.9f, rr * 3.2f, mulAlpha(color, 0.22f * lampA));
      flare(ctx, lamp.x, lamp.y, rr, color, lampA);
    }

    // --- Traffic signals ---
    for (const Signal& s : signals) {
      const float r = std::max(2.0f, proj.height * 0.012f * s.scale);
      ctx.fillRect(s.x - r * 1.6f, s.y - r * 1.1f, r * 3.2f, r * 2.2f, rgbaf(20, 26, 42, 0.9f));
      flare(ctx, s.x, s.y, r * 2.4f, rgbaf(40, 235, 200, 0.95f), 0.85f);
    }

    // --- Tower beacon ---
    const float beaconY = tower.baseY - tower.height * 1.02f;
    const float towerPulse = (std::sin(tm / 900) + 1) / 2;
    flare(ctx, tower.x, beaconY, std::max(3.0f, height * 0.012f), rgbaf(255, 120, 90, 0.95f), 0.35f + towerPulse * 0.65f);

    // --- Rooftop warning lights ---
    for (const Beacon& b : beacons) {
      const float pulse = (std::sin(tm / 640 + b.phase) + 1) / 2;
      if (pulse < 0.5f) continue;
      flare(ctx, b.x, b.y, std::max(2.0f, height * 0.006f), rgbaf(255, 70, 70, 0.95f), pulse);
    }

    // --- Neon signage ---
    for (Sign& sign : signs) {
      sign.flickerAt -= dt;
      if (sign.flickerAt <= 0) {
        sign.flickerFor = 90 + rnd() * 200;
        sign.flickerAt = 3500 + rnd() * 11000;
      }
      float intensity = 0.7f + std::sin(tm / 700 + sign.phase) * 0.12f;
      if (sign.flickerFor > 0) {
        sign.flickerFor -= dt;
        intensity = rnd() < 0.5f ? 0.08f : 0.95f;
      }
      const float n = static_cast<float>(sign.chars.size());
      ctx.globalAlpha = intensity * 0.2f;
      ctx.fillRect(sign.x - sign.size * 0.7f, sign.y - sign.size * 0.7f, sign.size * 1.4f, n * sign.size * 1.14f + sign.size * 0.45f,
                   sign.color);
      ctx.globalAlpha = intensity;
      for (size_t i = 0; i < sign.chars.size(); ++i) {
        const float cy = sign.y + i * sign.size * 1.14f;
        // shadowBlur 12 * intensity in the sign colour
        ctx.glow(sign.x, cy, sign.size * 0.5f + 12 * intensity, mulAlpha(sign.color, 0.35f));
        ctx.text(sign.chars[i], sign.x, cy, sign.size, 600, sign.color, 0.5f, Baseline::Middle);
      }
    }
    ctx.globalAlpha = 1;
  }
};

void drawTokyo(const SceneFrame& f) {
  static Tokyo scene;
  scene.tick(f);
}

}  // namespace
}  // namespace shiba::ui::themes_b

SHIBA_THEME_SCENE("tokyo", shiba::ui::themes_b::drawTokyo);
