// The theme table (theme/themes/*.ts) and the window/sidebar backgrounds.
//
// Two strengths (Linear / Raycast skin, native/DESIGN.md "Canvas"):
//   - quiet (the interface is shown): colour themes are the flat #0d0e11 canvas
//     with a soft glow in the theme's hues near the top (renderQuiet); animated
//     themes keep animating, graded, under a canvas-coloured scrim (kSceneScrim)
//     so they read as ambience.
//   - full (wallpaper mode, the eye toggle): the full wallpaper as before:
//     colour themes near-black with the theme hues as deep glows, bright animated
//     scenes with a night grade (Grade table below).
// Moved out of theme.cpp so the background look can evolve on its own; the
// public declarations stay in shiba/ui/theme.hpp (plus the cache accessors in
// shiba/ui/backgrounds.hpp, which documents the glass contract).
//
// The background is a static image rendered on the CPU into a texture at the
// window's pixel size, then drawn as a single quad:
//   base gradient (the theme's CSS background, or a richer 3-stop base for the
//   colour themes) -> 3-4 large soft colour fields blended in OKLab (perceptual,
//   so overlaps stay clean instead of going muddy) -> vignette -> the body's 8%
//   black wash -> ~3% film grain from a small tiled noise tile, which doubles as
//   dither so the smooth gradients never band.
// The smooth part is evaluated on a coarse grid and bilinearly upsampled (it has
// no detail finer than a few percent of the window); only the grain is per pixel.
#include "shiba/ui/backgrounds.hpp"

#include "shiba/ui/theme.hpp"
#include "shiba/ui/theme_scenes.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

Background diagonal(ImU32 a, ImU32 b) { return Background{GradientType::Linear, 135.0f, {0.5f, 0.5f}, {{a, 0.0f}, {b, 1.0f}}}; }

Background linear(float angle, std::initializer_list<std::pair<const char*, float>> stops) {
  Background bg{GradientType::Linear, angle, {0.5f, 0.5f}, {}};
  for (const auto& [c, p] : stops) bg.stops.push_back({hex(c), p / 100.0f});
  return bg;
}

Background radial(float cx, float cy, std::initializer_list<std::pair<const char*, float>> stops) {
  Background bg{GradientType::Radial, 0.0f, {cx / 100.0f, cy / 100.0f}, {}};
  for (const auto& [c, p] : stops) bg.stops.push_back({hex(c), p / 100.0f});
  return bg;
}

Gradient make(const char* id, const char* name, const char* s0, const char* s1, const char* contrast, ThemeKind kind,
              const char* decoration, const char* unlockedBy, const char* cardTint,
              std::optional<Background> backgroundCss = std::nullopt) {
  Gradient g;
  g.id = id;
  g.name = name;
  g.stops[0] = hex(s0);
  g.stops[1] = hex(s1);
  g.contrast = hex(contrast);
  g.kind = kind;
  g.decoration = decoration;
  g.unlockedBy = unlockedBy;
  g.hasBackgroundCss = backgroundCss.has_value();
  g.background = backgroundCss ? *backgroundCss : diagonal(g.stops[0], g.stops[1]);
  g.cardTint = hex(cardTint);
  return g;
}

std::vector<Gradient> buildThemes() {
  constexpr ThemeKind C = ThemeKind::Color;
  constexpr ThemeKind E = ThemeKind::Effect;
  std::vector<Gradient> t;
  // ---- colour themes (theme/themes/<id>.ts) ----
  t.push_back(make("indigo", "Indigo 💜", "#6366f1", "#8b5cf6", "#ffffff", C, "", "", "#e2defb"));
  t.push_back(make("ocean", "Ocean 🌊", "#06b6d4", "#3b82f6", "#ffffff", C, "", "", "#cbedf8"));
  t.push_back(make("sunset", "Sunset 🌅", "#f97316", "#ec4899", "#ffffff", C, "", "", "#fce0cd"));
  t.push_back(make("pink", "Pink 🌸", "#ec4899", "#be185d", "#ffffff", C, "", "", "#fbd0e4"));
  t.push_back(make("grape", "Grape 🍇", "#a855f7", "#6366f1", "#ffffff", C, "", "", "#e8d4f7"));
  t.push_back(make("gold", "Gold ✨", "#f59e0b", "#ef4444", "#ffffff", C, "", "", "#fbe3bd"));
  t.push_back(make("yellow", "Yellow 🍋", "#fde047", "#facc15", "#422006", C, "", "", "#fdf3c4"));
  t.push_back(make("green", "Green 🌿", "#22c55e", "#15803d", "#ffffff", C, "", "", "#cdeed9"));
  t.push_back(make("midnight", "Midnight 🌙", "#1e293b", "#4f46e5", "#ffffff", C, "", "", "#d3d8ec"));
  t.push_back(make("dark", "Dark 🖤", "#374151", "#111827", "#ffffff", C, "", "", "#d9dbe0"));
  t.push_back(make("white", "White 🤍", "#ffffff", "#dbe2ea", "#1f2937", C, "", "", "#ffffff"));
  t.push_back(make("rainbow", "Rainbow 🌈", "#ff5f6d", "#7b6bff", "#ffffff", C, "", "", "#f6e2f2",
                   linear(135, {{"#ff5f6d", 0}, {"#ffa751", 18}, {"#ffe259", 34}, {"#47e891", 52}, {"#35d0ff", 68},
                                {"#7b6bff", 85}, {"#ff6bd6", 100}})));
  // ---- effect themes (theme/themes/<id>.tsx); the animated scenes come in Wave C ----
  t.push_back(make("forest", "Forest 🌲", "#22c55e", "#0ea5e9", "#ffffff", E, "forest", "tasks-1", "#cdf0d9"));
  t.push_back(make("doge", "Doge 🐕", "#fde68a", "#fbbf24", "#4a2e00", E, "doge", "devtools-1h", "#fbe6a8"));
  t.push_back(make("sakura", "Sakura 🌸", "#fff4f8", "#f7b8d2", "#c81d63", E, "sakura", "timers-1", "#fcd3e4"));
  t.push_back(make("underwater", "Underwater 🐠", "#3ec6e0", "#062a44", "#ffffff", E, "underwater", "timerusage-50h", "#d3eef6"));
  t.push_back(make("snow", "Snow ❄️", "#1b2846", "#41608f", "#eaf2ff", E, "snow", "timerusage-10h", "#cfe0f5"));
  t.push_back(make("summer", "Summer 🏖️", "#7dd3fc", "#f7dd9e", "#7a2e0e", E, "summer", "timerusage-1h", "#fbe4ae",
                   linear(180, {{"#bae6fd", 0}, {"#7dd3fc", 30}, {"#38bdf8", 44}, {"#0ea5e9", 62}, {"#0369a1", 74},
                                {"#f2d08a", 76}, {"#f7dd9e", 100}})));
  t.push_back(make("hacker", "Hacker Mode 💻", "#020604", "#0c2a17", "#39ff88", E, "hacker", "devtools-250h", "#b8f0cd"));
  t.push_back(make("antigravity", "Antigravity ✨", "#150f36", "#4c1d95", "#ffffff", E, "antigravity", "", "#ece6fb"));
  t.push_back(make("aquarium", "Aquarium 🐠", "#4fc3d9", "#0a5a7a", "#ffffff", E, "aquarium", "", "#e0f4f8"));
  t.push_back(make("blizzard", "Blizzard 🌨️", "#0a1730", "#33517f", "#ffffff", E, "blizzard", "", "#e8eef8"));
  t.push_back(make("spaceinvaders", "Space Invaders 👾", "#05010f", "#0b1030", "#8affc1", E, "spaceinvaders", "games-1h", "#e2e6f5",
                   radial(50, 20, {{"#10123a", 0}, {"#05010f", 70}})));
  t.push_back(make("flappybird", "Flappy Bird 🐤", "#4ec0ca", "#ded894", "#0d3b2e", E, "flappybird", "games-10h", "#e6f6f2",
                   linear(180, {{"#4ec0ca", 0}, {"#7ad0d6", 70}, {"#ded894", 100}})));
  t.push_back(make("pacman", "Pac-Man 🟡", "#05010f", "#141a4d", "#ffe11a", E, "pacman", "games-25h", "#e5e7f6",
                   radial(50, 40, {{"#171f57", 0}, {"#05010f", 75}})));
  t.push_back(make("platformer", "Pixel Quest 🎮", "#7ec0ff", "#c8f0a0", "#112233", E, "platformer", "games-100h", "#eaf6ff",
                   linear(180, {{"#7ec0ff", 0}, {"#a9dcff", 60}, {"#d7f3b0", 100}})));
  t.push_back(make("tokyo", "Tokyo 🗼", "#ffa62b", "#17c8d6", "#ffffff", E, "tokyo", "", "#f7e4c9",
                   linear(180, {{"#040917", 0}, {"#071230", 30}, {"#0d2048", 52}, {"#14365f", 68}, {"#1c4a6d", 78},
                                {"#0b1428", 100}})));
  return t;
}

}  // namespace

const std::vector<Gradient>& gradients() {
  static const std::vector<Gradient> themes = buildThemes();
  return themes;
}

std::vector<const Gradient*> colorGradients() {
  std::vector<const Gradient*> out;
  for (const auto& g : gradients())
    if (g.kind == ThemeKind::Color) out.push_back(&g);
  return out;
}

std::vector<const Gradient*> effectGradients() {
  std::vector<const Gradient*> out;
  for (const auto& g : gradients())
    if (g.kind == ThemeKind::Effect) out.push_back(&g);
  return out;
}

std::string resolveGradientId(std::string_view id) {
  // Rose was dropped for being a near-duplicate of Sunset.
  static const std::map<std::string, std::string, std::less<>> retired = {{"rose", "sunset"}};
  auto it = retired.find(id);
  return it != retired.end() ? it->second : std::string(id);
}

const Gradient& getGradient(std::string_view id) {
  const std::string resolved = resolveGradientId(id);
  for (const auto& g : gradients())
    if (g.id == resolved) return g;
  return gradients().front();
}

bool isGradientUnlocked(const Gradient& g, const std::set<std::string>& unlocked) {
  return g.unlockedBy.empty() || unlocked.count(g.unlockedBy) > 0;
}

// ---- Background looks ----------------------------------------------------------

namespace {

// A soft colour field: an elliptical Gaussian blob in window fractions.
struct Field {
  float x, y;    // centre (0..1 of the window; may sit outside)
  float rx, ry;  // radii (0..1 of the window width / height)
  const char* color;
  float strength;  // peak blend weight (0..1)
};

struct Look {
  const char* id;
  // Base override for the colour themes: 3 stops along `angle` (CSS degrees).
  // nullptr keeps the theme's CSS background (effect themes: the scene's sky).
  const char* base[3];
  float angle;
  std::vector<Field> fields;
  float vignette;  // darkening at the corners (0..1)
  float grain;     // grain amplitude, in 8-bit levels (~5 = 3% overlay noise)
};

const std::vector<Look>& looks() {
  static const std::vector<Look> v = {
      // ---- colour themes: dark mode. A near-black base tinted with the theme's
      // hue, the theme's colours as deep glows, a strong vignette, grain. ----
      {"indigo", {"#0a0a15", "#0c0b1c", "#100b22"}, 150,
       {{0.06f, 0.02f, 0.60f, 0.62f, "#5457e8", 0.50f}, {0.96f, 0.08f, 0.45f, 0.50f, "#4338ca", 0.38f},
        {0.86f, 1.00f, 0.60f, 0.55f, "#8b3fe0", 0.40f}, {0.16f, 0.96f, 0.50f, 0.45f, "#2e2a8a", 0.42f}},
       0.42f, 5.0f},
      {"ocean", {"#050f18", "#061322", "#07122a"}, 150,
       {{0.06f, 0.04f, 0.58f, 0.60f, "#0aa5c6", 0.42f}, {0.94f, 0.08f, 0.50f, 0.50f, "#2563eb", 0.40f},
        {0.82f, 1.00f, 0.60f, 0.55f, "#1e3a8a", 0.48f}, {0.14f, 0.94f, 0.50f, 0.45f, "#0f766e", 0.36f}},
       0.42f, 5.0f},
      {"sunset", {"#140a0b", "#160a12", "#150817"}, 150,
       {{0.06f, 0.03f, 0.58f, 0.60f, "#ea6a12", 0.44f}, {0.94f, 0.10f, 0.45f, 0.50f, "#d61f45", 0.36f},
        {0.84f, 1.00f, 0.60f, 0.55f, "#a0249f", 0.40f}, {0.18f, 0.96f, 0.50f, 0.45f, "#c2410c", 0.30f}},
       0.42f, 5.0f},
      {"pink", {"#14080f", "#150913", "#120611"}, 150,
       {{0.08f, 0.04f, 0.58f, 0.60f, "#e0408e", 0.42f}, {0.94f, 0.12f, 0.45f, 0.50f, "#b026c4", 0.32f},
        {0.82f, 1.00f, 0.60f, 0.55f, "#9d174d", 0.48f}, {0.16f, 0.94f, 0.50f, 0.45f, "#c0266e", 0.32f}},
       0.42f, 5.0f},
      {"grape", {"#0e0a17", "#100a1e", "#0b0b1e"}, 150,
       {{0.06f, 0.04f, 0.58f, 0.60f, "#9b4ae8", 0.46f}, {0.96f, 0.08f, 0.45f, 0.50f, "#c02a86", 0.26f},
        {0.80f, 1.00f, 0.60f, 0.55f, "#4338ca", 0.44f}, {0.14f, 0.92f, 0.50f, 0.45f, "#6d28d9", 0.38f}},
       0.42f, 5.0f},
      {"gold", {"#130c06", "#140b08", "#130808"}, 150,
       {{0.06f, 0.03f, 0.58f, 0.60f, "#e8920a", 0.42f}, {0.94f, 0.10f, 0.45f, 0.50f, "#e8641a", 0.32f},
        {0.82f, 1.00f, 0.60f, 0.55f, "#c42020", 0.38f}, {0.18f, 0.94f, 0.50f, 0.45f, "#b45309", 0.32f}},
       0.42f, 5.0f},
      {"yellow", {"#110f08", "#13110a", "#110f07"}, 150,
       {{0.08f, 0.04f, 0.58f, 0.60f, "#e6b812", 0.40f}, {0.96f, 0.10f, 0.45f, 0.50f, "#e08a0b", 0.28f},
        {0.80f, 1.00f, 0.60f, 0.55f, "#a16207", 0.40f}, {0.14f, 0.96f, 0.50f, 0.45f, "#7c9a1c", 0.20f}},
       0.42f, 5.0f},
      {"green", {"#06110b", "#07140d", "#060f09"}, 150,
       {{0.06f, 0.03f, 0.58f, 0.60f, "#1fb257", 0.40f}, {0.94f, 0.12f, 0.45f, 0.50f, "#0f9488", 0.34f},
        {0.82f, 1.00f, 0.60f, 0.55f, "#166534", 0.46f}, {0.16f, 0.94f, 0.50f, 0.45f, "#15803d", 0.30f}},
       0.42f, 5.0f},
      {"midnight", {"#080b15", "#0a0d1e", "#0c0d28"}, 150,
       {{0.08f, 0.04f, 0.55f, 0.55f, "#0b1122", 0.55f}, {0.88f, 0.96f, 0.62f, 0.62f, "#4f46e5", 0.48f},
        {0.96f, 0.12f, 0.40f, 0.45f, "#1e4fb0", 0.26f}, {0.30f, 0.86f, 0.45f, 0.40f, "#5b2bb8", 0.26f}},
       0.44f, 5.0f},
      {"dark", {"#121419", "#0d0f13", "#08090c"}, 150,
       {{0.10f, 0.04f, 0.55f, 0.55f, "#2a2f3a", 0.42f}, {0.86f, 0.94f, 0.60f, 0.60f, "#040507", 0.50f},
        {0.94f, 0.10f, 0.40f, 0.45f, "#1b2436", 0.30f}, {0.20f, 0.90f, 0.45f, 0.40f, "#1f1c34", 0.22f}},
       0.44f, 5.0f},
      {"white", {"#17181c", "#121316", "#0e0f12"}, 150,
       {{0.06f, 0.03f, 0.58f, 0.60f, "#3a404c", 0.42f}, {0.96f, 0.08f, 0.45f, 0.50f, "#1f2a3c", 0.34f},
        {0.84f, 1.00f, 0.60f, 0.55f, "#272135", 0.28f}, {0.14f, 0.94f, 0.50f, 0.45f, "#1a2a2a", 0.24f}},
       0.40f, 4.5f},
      {"rainbow", {"#0c0a13", "#0b0b15", "#0a0c13"}, 150,
       {{0.04f, 0.04f, 0.45f, 0.50f, "#e04a5c", 0.40f}, {0.34f, -0.04f, 0.40f, 0.36f, "#d98a2c", 0.28f},
        {0.70f, 0.02f, 0.40f, 0.40f, "#1fa8d6", 0.32f}, {0.98f, 0.40f, 0.40f, 0.45f, "#5b4ce0", 0.40f},
        {0.78f, 1.02f, 0.45f, 0.42f, "#d64aae", 0.36f}, {0.20f, 0.98f, 0.45f, 0.42f, "#22b86c", 0.28f}},
       0.42f, 5.0f},
      // ---- effect themes: atmosphere for the sky the scene leaves visible ----
      {"forest", {nullptr, nullptr, nullptr}, 0,
       {{0.88f, -0.02f, 0.45f, 0.50f, "#fff3b0", 0.45f}, {0.12f, 0.08f, 0.45f, 0.45f, "#7ee0a8", 0.30f},
        {0.50f, 0.55f, 0.80f, 0.22f, "#d8f5ec", 0.22f}},
       0.18f, 4.0f},
      {"doge", {nullptr, nullptr, nullptr}, 0,
       {{0.10f, 0.04f, 0.55f, 0.55f, "#fff4c7", 0.50f}, {0.86f, 0.92f, 0.50f, 0.50f, "#ffc94d", 0.40f},
        {0.60f, 0.40f, 0.45f, 0.35f, "#ffe9a8", 0.20f}},
       0.12f, 4.0f},
      {"sakura", {nullptr, nullptr, nullptr}, 0,
       {{0.10f, 0.04f, 0.55f, 0.55f, "#ffffff", 0.55f}, {0.92f, 0.18f, 0.45f, 0.45f, "#ffd6c4", 0.35f},
        {0.76f, 0.96f, 0.55f, 0.50f, "#f19cc4", 0.35f}, {0.20f, 0.90f, 0.45f, 0.45f, "#f9c7e0", 0.30f}},
       0.08f, 3.5f},
      {"underwater", {nullptr, nullptr, nullptr}, 0,
       {{0.50f, -0.12f, 0.80f, 0.50f, "#9ef0ff", 0.45f}, {0.86f, 1.02f, 0.55f, 0.50f, "#031a2c", 0.55f},
        {0.10f, 0.86f, 0.45f, 0.45f, "#0b4f6c", 0.35f}},
       0.30f, 4.0f},
      {"snow", {nullptr, nullptr, nullptr}, 0,
       {{0.63f, 0.07f, 0.32f, 0.38f, "#c8d8ff", 0.32f}, {0.10f, 0.10f, 0.45f, 0.45f, "#101a33", 0.40f},
        {0.50f, 0.86f, 0.90f, 0.30f, "#6a86b8", 0.30f}},
       0.30f, 4.0f},
      {"summer", {nullptr, nullptr, nullptr}, 0,
       {{0.84f, 0.04f, 0.32f, 0.34f, "#fffbe0", 0.55f}, {0.10f, 0.05f, 0.45f, 0.35f, "#e0f4ff", 0.30f}}, 0.10f, 3.5f},
      {"hacker", {nullptr, nullptr, nullptr}, 0,
       {{0.50f, -0.04f, 0.70f, 0.45f, "#0f3a22", 0.45f}, {0.90f, 0.92f, 0.50f, 0.50f, "#000000", 0.40f},
        {0.10f, 0.60f, 0.40f, 0.40f, "#0a2416", 0.30f}},
       0.40f, 4.0f},
      {"antigravity", {nullptr, nullptr, nullptr}, 0,
       {{0.16f, 0.20f, 0.50f, 0.40f, "#3a2a8f", 0.45f}, {0.86f, 0.76f, 0.55f, 0.50f, "#7a2fb8", 0.40f},
        {0.62f, 0.28f, 0.40f, 0.30f, "#c04f9a", 0.18f}, {0.30f, 0.92f, 0.45f, 0.35f, "#1b3a8a", 0.30f}},
       0.35f, 4.0f},
      {"aquarium", {nullptr, nullptr, nullptr}, 0,
       {{0.50f, -0.12f, 0.80f, 0.50f, "#b8f3ff", 0.45f}, {0.86f, 0.96f, 0.55f, 0.50f, "#06455f", 0.45f},
        {0.14f, 0.90f, 0.45f, 0.45f, "#0d6b80", 0.30f}},
       0.25f, 4.0f},
      {"blizzard", {nullptr, nullptr, nullptr}, 0,
       {{0.50f, 0.10f, 0.90f, 0.40f, "#3d5f93", 0.30f}, {0.90f, 0.92f, 0.50f, 0.50f, "#08142a", 0.40f},
        {0.14f, 0.70f, 0.45f, 0.40f, "#5677a8", 0.20f}},
       0.32f, 4.0f},
      {"spaceinvaders", {nullptr, nullptr, nullptr}, 0,
       {{0.20f, 0.30f, 0.40f, 0.35f, "#2a1a5e", 0.35f}, {0.86f, 0.60f, 0.45f, 0.40f, "#0d2a5a", 0.35f},
        {0.60f, 0.15f, 0.35f, 0.30f, "#3a1050", 0.20f}},
       0.35f, 4.0f},
      {"flappybird", {nullptr, nullptr, nullptr}, 0,
       {{0.86f, 0.08f, 0.32f, 0.35f, "#fff6c8", 0.40f}, {0.20f, 0.14f, 0.45f, 0.35f, "#8fe0e6", 0.25f}}, 0.08f, 3.5f},
      {"pacman", {nullptr, nullptr, nullptr}, 0, {{0.50f, 0.40f, 0.60f, 0.50f, "#222a7a", 0.25f}}, 0.35f, 4.0f},
      {"platformer", {nullptr, nullptr, nullptr}, 0,
       {{0.86f, 0.06f, 0.32f, 0.35f, "#fffbe6", 0.50f}, {0.14f, 0.10f, 0.45f, 0.35f, "#c8e6ff", 0.30f}}, 0.06f, 3.5f},
      {"tokyo", {nullptr, nullptr, nullptr}, 0,
       {{0.50f, 0.76f, 0.80f, 0.25f, "#ff5f8f", 0.22f}, {0.76f, 0.70f, 0.40f, 0.20f, "#ffa62b", 0.16f},
        {0.20f, 0.12f, 0.50f, 0.40f, "#0a1838", 0.35f}},
       0.35f, 4.0f},
  };
  return v;
}

const Look* lookFor(const std::string& id) {
  for (const Look& l : looks())
    if (id == l.id) return &l;
  return nullptr;
}

// Dark grade for the bright animated themes, so dark glass sits well on them:
// the sky (the static image under the scene) is dimmed in OKLab lightness, and
// a night wash (a deep tinted colour, top and bottom alphas) goes over the scene
// itself. Scenes that are already dark are not listed and stay as they are.
struct Grade {
  const char* id;
  float skyL;         // OKLab lightness multiplier for the static sky (1 = unchanged)
  const char* wash;   // wash colour over sky + scene
  float washTop, washBottom;
};

const Grade* gradeFor(const std::string& id) {
  static const Grade grades[] = {
      {"sakura", 0.42f, "#14060f", 0.56f, 0.46f},     {"summer", 0.50f, "#040b18", 0.50f, 0.58f},
      {"forest", 0.56f, "#030a08", 0.44f, 0.40f},     {"doge", 0.50f, "#100a03", 0.52f, 0.46f},
      {"platformer", 0.52f, "#050a18", 0.50f, 0.44f}, {"flappybird", 0.52f, "#04101a", 0.50f, 0.44f},
      {"underwater", 0.80f, "#010812", 0.30f, 0.24f}, {"aquarium", 0.70f, "#010812", 0.40f, 0.32f},
  };
  for (const Grade& g : grades)
    if (id == g.id) return &g;
  return nullptr;
}

// ---- Colour maths ------------------------------------------------------------------

struct Vec3 {
  float x, y, z;
};

float srgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float linearToSrgb(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

// sRGB (0..1) <-> OKLab (Björn Ottosson's reference matrices).
Vec3 toOklab(Vec3 s) {
  const float r = srgbToLinear(s.x), g = srgbToLinear(s.y), b = srgbToLinear(s.z);
  const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
  const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
  const float q = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
  return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * q,
          1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * q,
          0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * q};
}
Vec3 fromOklab(Vec3 c) {
  const float l = c.x + 0.3963377774f * c.y + 0.2158037573f * c.z;
  const float m = c.x - 0.1055613458f * c.y - 0.0638541728f * c.z;
  const float q = c.x - 0.0894841775f * c.y - 1.2914855480f * c.z;
  const float L = l * l * l, M = m * m * m, Q = q * q * q;
  return {linearToSrgb(4.0767416621f * L - 3.3077115913f * M + 0.2309699292f * Q),
          linearToSrgb(-1.2684380046f * L + 2.6097574011f * M - 0.3413193965f * Q),
          linearToSrgb(-0.0041960863f * L - 0.7034186147f * M + 1.7076147010f * Q)};
}

Vec3 toVec(ImU32 c) {
  return {((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f, ((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f,
          ((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f};
}

// CSS gradient colour at a pixel (stops interpolated in sRGB, like CSS).
struct BasePainter {
  const Background* bg;
  float w, h;
  float dirX = 0, dirY = 0, len = 1, cx = 0, cy = 0, radius = 1;
  BasePainter(const Background& b, float width, float height) : bg(&b), w(width), h(height) {
    if (b.type == GradientType::Linear) {
      const float a = b.angleDeg * 3.14159265f / 180.0f;
      dirX = std::sin(a);
      dirY = -std::cos(a);
      len = std::max(1e-3f, std::fabs(w * dirX) + std::fabs(h * dirY));
    } else {
      cx = b.center.x * w;
      cy = b.center.y * h;
      const float dx = std::max(cx, w - cx), dy = std::max(cy, h - cy);
      radius = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
    }
  }
  Vec3 at(float x, float y) const {
    float t;
    if (bg->type == GradientType::Linear)
      t = ((x - w * 0.5f) * dirX + (y - h * 0.5f) * dirY) / len + 0.5f;
    else
      t = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) / radius;
    const auto& s = bg->stops;
    if (s.empty()) return {0, 0, 0};
    if (t <= s.front().pos) return toVec(s.front().color);
    for (size_t i = 1; i < s.size(); ++i)
      if (t <= s[i].pos) {
        const float span = std::max(1e-6f, s[i].pos - s[i - 1].pos);
        const float k = (t - s[i - 1].pos) / span;
        const Vec3 a = toVec(s[i - 1].color), b = toVec(s[i].color);
        return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
      }
    return toVec(s.back().color);
  }
};

// A 128x128 tile of triangular-distributed noise in [-1, 1], tiled over the image.
const std::vector<float>& grainTile() {
  static const std::vector<float> tile = [] {
    std::vector<float> t(128 * 128);
    uint32_t s = 0x9e3779b9u;
    auto next = [&] {
      s ^= s << 13;
      s ^= s >> 17;
      s ^= s << 5;
      return (s & 0xFFFFFF) / 16777216.0f;
    };
    for (float& v : t) v = next() + next() - 1.0f;
    return t;
  }();
  return tile;
}

float smooth01(float e0, float e1, float x) {
  const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

// Renders the background for `g` at w x h pixels into `out` (RGBA8, opaque).
// `boost` > 1 strengthens the colour fields and softens the vignette: small
// swatches need the theme's glows more visible to tell the themes apart.
void renderBackground(const Gradient& g, int w, int h, unsigned char* out, float boost = 1.0f) {
  const Look* look = lookFor(g.id);
  Background base = g.background;
  if (look != nullptr && look->base[0] != nullptr) {
    base = Background{GradientType::Linear, look->angle, {0.5f, 0.5f},
                      {{hex(look->base[0]), 0.0f}, {hex(look->base[1]), 0.5f}, {hex(look->base[2]), 1.0f}}};
  }
  const BasePainter painter(base, static_cast<float>(w), static_cast<float>(h));
  struct LabField {
    float x, y, irx2, iry2, s;
    Vec3 lab;
  };
  std::vector<LabField> fields;
  if (look != nullptr)
    for (const Field& f : look->fields)
      fields.push_back({f.x * w, f.y * h, 1.0f / (f.rx * w * f.rx * w), 1.0f / (f.ry * h * f.ry * h), std::min(0.95f, f.strength * boost),
                        toOklab(toVec(hex(f.color)))});
  const Grade* grade = gradeFor(g.id);
  const float skyL = grade ? grade->skyL : 1.0f;
  const float vignette = (look ? look->vignette : 0.15f) / boost;
  const float grain = look ? look->grain : 4.0f;
  constexpr float kWash = 0.92f;  // body: the gradient under an 8% black wash

  // Smooth part on a coarse grid (one sample per `step` pixels, plus an edge row).
  const int step = 6;
  const int gw = w / step + 2, gh = h / step + 2;
  std::vector<float> grid(static_cast<size_t>(gw) * gh * 3);
  for (int gy = 0; gy < gh; ++gy)
    for (int gx = 0; gx < gw; ++gx) {
      const float x = static_cast<float>(gx * step) + 0.5f, y = static_cast<float>(gy * step) + 0.5f;
      Vec3 lab = toOklab(painter.at(x, y));
      for (const LabField& f : fields) {
        const float d2 = (x - f.x) * (x - f.x) * f.irx2 + (y - f.y) * (y - f.y) * f.iry2;
        const float k = f.s * std::exp(-2.5f * d2);
        lab.x += (f.lab.x - lab.x) * k;
        lab.y += (f.lab.y - lab.y) * k;
        lab.z += (f.lab.z - lab.z) * k;
      }
      lab.x *= skyL;
      const float vx = (x / w - 0.5f) * 1.414f, vy = (y / h - 0.5f) * 1.414f * 1.1f;
      const float r = std::sqrt(vx * vx + vy * vy);
      const float v = smooth01(0.35f, 1.1f, r);
      lab.x *= 1.0f - vignette * v * v;
      const Vec3 s = fromOklab(lab);
      float* o = &grid[(static_cast<size_t>(gy) * gw + gx) * 3];
      o[0] = s.x * kWash * 255.0f;
      o[1] = s.y * kWash * 255.0f;
      o[2] = s.z * kWash * 255.0f;
    }

  // Upsample + grain, per pixel.
  const std::vector<float>& tile = grainTile();
  const float inv = 1.0f / step;
  for (int y = 0; y < h; ++y) {
    const float fy = y * inv;
    const int y0 = std::min(static_cast<int>(fy), gh - 2);
    const float ty = fy - y0;
    const float* r0 = &grid[static_cast<size_t>(y0) * gw * 3];
    const float* r1 = r0 + static_cast<size_t>(gw) * 3;
    const float* trow = &tile[static_cast<size_t>(y & 127) * 128];
    unsigned char* o = out + static_cast<size_t>(y) * w * 4;
    for (int x = 0; x < w; ++x) {
      const float fx = x * inv;
      const int x0 = std::min(static_cast<int>(fx), gw - 2);
      const float tx = fx - x0;
      const float* a = r0 + x0 * 3;
      const float* b = r1 + x0 * 3;
      const float n = trow[x & 127] * grain;
      for (int c = 0; c < 3; ++c) {
        const float top = a[c] + (a[c + 3] - a[c]) * tx;
        const float bot = b[c] + (b[c + 3] - b[c]) * tx;
        const float v = top + (bot - top) * ty + n;
        o[c] = static_cast<unsigned char>(std::clamp(v + 0.5f, 0.0f, 255.0f));
      }
      o[3] = 255;
      o += 4;
    }
  }
}

// The quiet canvas for a colour theme: flat #0d0e11 with two soft glows in the
// theme's first two hues near the top (~16% / ~11% at their centres, blended in
// OKLab), a faint third one at the bottom right, and light grain as dither.
void renderQuiet(const Gradient& g, int w, int h, unsigned char* out) {
  const Look* look = lookFor(g.id);
  struct Glow {
    float x, y, rx, ry, s;
    Vec3 lab;
  };
  auto colorOf = [&](int i) {
    return look != nullptr && static_cast<int>(look->fields.size()) > i ? hex(look->fields[i].color) : g.stops[std::min(i, 1)];
  };
  const Glow glows[] = {
      {0.46f * w, -0.10f * h, 0.42f * w, 0.46f * h, 0.17f, toOklab(toVec(colorOf(0)))},
      {0.90f * w, -0.06f * h, 0.30f * w, 0.36f * h, 0.12f, toOklab(toVec(colorOf(1)))},
      {1.00f * w, 1.08f * h, 0.40f * w, 0.36f * h, 0.06f, toOklab(toVec(colorOf(2)))},
  };
  const Vec3 base = toOklab(toVec(hex("#0d0e11")));
  const int step = 6;
  const int gw = w / step + 2, gh = h / step + 2;
  std::vector<float> grid(static_cast<size_t>(gw) * gh * 3);
  for (int gy = 0; gy < gh; ++gy)
    for (int gx = 0; gx < gw; ++gx) {
      const float x = static_cast<float>(gx * step) + 0.5f, y = static_cast<float>(gy * step) + 0.5f;
      Vec3 lab = base;
      for (const Glow& f : glows) {
        const float d2 = (x - f.x) * (x - f.x) / (f.rx * f.rx) + (y - f.y) * (y - f.y) / (f.ry * f.ry);
        const float k = f.s * std::exp(-2.2f * d2);
        lab.x += (f.lab.x - lab.x) * k;
        lab.y += (f.lab.y - lab.y) * k;
        lab.z += (f.lab.z - lab.z) * k;
      }
      const Vec3 c = fromOklab(lab);
      float* o = &grid[(static_cast<size_t>(gy) * gw + gx) * 3];
      o[0] = c.x * 255.0f;
      o[1] = c.y * 255.0f;
      o[2] = c.z * 255.0f;
    }
  const std::vector<float>& tile = grainTile();
  const float inv = 1.0f / step;
  constexpr float kGrain = 1.6f;
  for (int y = 0; y < h; ++y) {
    const float fy = y * inv;
    const int y0 = std::min(static_cast<int>(fy), gh - 2);
    const float ty = fy - y0;
    const float* r0 = &grid[static_cast<size_t>(y0) * gw * 3];
    const float* r1 = r0 + static_cast<size_t>(gw) * 3;
    const float* trow = &tile[static_cast<size_t>(y & 127) * 128];
    unsigned char* o = out + static_cast<size_t>(y) * w * 4;
    for (int x = 0; x < w; ++x) {
      const float fx = x * inv;
      const int x0 = std::min(static_cast<int>(fx), gw - 2);
      const float tx = fx - x0;
      const float* a = r0 + x0 * 3;
      const float* b = r1 + x0 * 3;
      const float n = trow[x & 127] * kGrain;
      for (int c = 0; c < 3; ++c) {
        const float top = a[c] + (a[c + 3] - a[c]) * tx;
        const float bot = b[c] + (b[c + 3] - b[c]) * tx;
        o[c] = static_cast<unsigned char>(std::clamp(top + (bot - top) * ty + n + 0.5f, 0.0f, 255.0f));
      }
      o[3] = 255;
      o += 4;
    }
  }
}

// Canvas-coloured scrim over an animated theme while the interface is shown.
constexpr float kSceneScrim = 0.70f;

// ---- Cache -------------------------------------------------------------------------

struct Cache {
  scene::OwnedTexture tex;
  const Gradient* gradient = nullptr;
  int wantW = 0, wantH = 0;  // pixel size the texture was rendered for
  int pendingW = 0, pendingH = 0;
  std::chrono::steady_clock::time_point pendingSince;
  uint64_t version = 0;
};
Cache g_cache;  // the full wallpaper (wallpaper mode, effect themes' sky)
Cache g_quiet;  // the quiet canvas of a colour theme

bool screenshotRun() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_SCREENSHOT");
    return v != nullptr && *v != '\0';
  }();
  return on;
}

// Texture size for a window of `pts` points: its pixel size, capped so a huge
// window does not allocate a huge texture (the image is smooth; the grain just
// gets marginally coarser).
void pixelSize(ImVec2 pts, int& w, int& h) {
  const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
  const float scale = std::max(1.0f, std::max(fb.x, fb.y));
  float pw = std::max(1.0f, pts.x * scale), ph = std::max(1.0f, pts.y * scale);
  constexpr float kMaxPixels = 6.0e6f, kMaxSide = 4096.0f;
  float k = std::min({1.0f, std::sqrt(kMaxPixels / (pw * ph)), kMaxSide / pw, kMaxSide / ph});
  w = std::max(1, static_cast<int>(std::lround(pw * k)));
  h = std::max(1, static_cast<int>(std::lround(ph * k)));
}

// Makes sure the cached image matches the theme and (once a resize settles) the
// window size. Returns false when there is nothing to draw yet.
bool ensureCache(ImVec2 windowPts, Cache& cache, bool quiet) {
  scene::pumpTextures();
  const Gradient* g = tokens().gradient;
  if (g == nullptr) return false;
  int w, h;
  pixelSize(windowPts, w, h);
  const bool themeChanged = g != cache.gradient;
  const bool sizeChanged = w != cache.wantW || h != cache.wantH;
  bool render = themeChanged || !cache.tex.valid();
  if (!render && sizeChanged) {
    // Live resize: keep stretching the old image until the size holds still.
    const auto now = std::chrono::steady_clock::now();
    if (w != cache.pendingW || h != cache.pendingH) {
      cache.pendingW = w;
      cache.pendingH = h;
      cache.pendingSince = now;
    }
    if (screenshotRun() || now - cache.pendingSince >= std::chrono::milliseconds(150))
      render = true;
    else
      requestRedrawIn(160);
  }
  if (!render) return true;
  unsigned char* px = cache.tex.begin(w, h);
  if (quiet) renderQuiet(*g, w, h, px);
  else renderBackground(*g, w, h, px);
  cache.tex.commit();
  cache.gradient = g;
  cache.wantW = cache.pendingW = w;
  cache.wantH = cache.pendingH = h;
  ++cache.version;
  return true;
}

bool ensureCache(ImVec2 windowPts) { return ensureCache(windowPts, g_cache, false); }

// The window rectangle in ImGui coordinates (the image always maps onto it).
void windowRect(ImVec2& min, ImVec2& max) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  min = vp->Pos;
  max = ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
}

}  // namespace

AppBackgroundImage appBackgroundImage() {
  AppBackgroundImage img;
  if (g_cache.tex.valid()) {
    img.texture = g_cache.tex.ref();
    img.widthPx = g_cache.tex.width();
    img.heightPx = g_cache.tex.height();
    img.valid = true;
  }
  return img;
}

uint64_t appBackgroundVersion() { return g_cache.version; }

bool appBackgroundFullStrength() { return app().wallpaperOnly; }

void drawAppBackground(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  ImVec2 wmin, wmax;
  windowRect(wmin, wmax);
  const Tokens& t = tokens();
  const Gradient* g = t.gradient;
  // Wallpaper mode shows the full wallpaper; otherwise colour themes are the
  // quiet canvas and animated themes go under a scrim.
  const bool full = appBackgroundFullStrength();
  const bool quietCanvas = !full && g != nullptr && g->kind == ThemeKind::Color;
  Cache& cache = quietCanvas ? g_quiet : g_cache;
  if (ensureCache(ImVec2(wmax.x - wmin.x, wmax.y - wmin.y), cache, quietCanvas)) {
    dl->AddImage(cache.tex.ref(), min, max);
  } else {
    dl->AddRectFilled(min, max, t.bg);
  }
  // DecorationOverlay: fixed, full window, z-index -1, pointer-events none: over
  // the body background, under everything else.
  if (drawActiveThemeScene(dl, min, max) && g != nullptr) drawThemeGrade(dl, min, max, *g);
  if (!full && g != nullptr && g->kind == ThemeKind::Effect) dl->AddRectFilled(min, max, setAlpha(t.bg, kSceneScrim));
}

void drawThemeGrade(ImDrawList* dl, ImVec2 min, ImVec2 max, const Gradient& g, float strength) {
  const Grade* grade = gradeFor(g.id);
  if (grade == nullptr) return;
  const ImU32 c = hex(grade->wash);
  const ImU32 top = setAlpha(c, std::min(0.9f, grade->washTop * strength));
  const ImU32 bottom = setAlpha(c, std::min(0.9f, grade->washBottom * strength));
  dl->AddRectFilledMultiColor(min, max, top, top, bottom, bottom);
}

void drawThemeSwatch(ImDrawList* dl, ImVec2 min, ImVec2 max, const Gradient& g) {
  // The theme's real background (same renderer as the window), rendered once
  // per theme at swatch size and cached. Swatches are small, so this is cheap.
  struct Entry {
    scene::OwnedTexture tex;
    int w = 0, h = 0;
  };
  static std::map<std::string, Entry> cache;
  const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
  const float scale = std::clamp(std::max(fb.x, fb.y), 1.0f, 3.0f);
  const int w = std::clamp(static_cast<int>(std::lround((max.x - min.x) * scale)), 8, 1024);
  const int h = std::clamp(static_cast<int>(std::lround((max.y - min.y) * scale)), 8, 1024);
  Entry& e = cache[g.id];
  if (!e.tex.valid() || std::abs(e.w - w) > 2 || std::abs(e.h - h) > 2) {
    unsigned char* px = e.tex.begin(w, h);
    renderBackground(g, w, h, px, 1.5f);
    e.tex.commit();
    e.w = w;
    e.h = h;
  }
  dl->AddImage(e.tex.ref(), min, max);
}

void drawSidebarBackground(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  // The same image, cut out where the sidebar sits, so it lines up with the
  // window background; then the sidebar's scrim (text there stays light).
  ImVec2 wmin, wmax;
  windowRect(wmin, wmax);
  const ImVec2 size(std::max(1.0f, wmax.x - wmin.x), std::max(1.0f, wmax.y - wmin.y));
  if (ensureCache(size)) {
    const ImVec2 uv0((min.x - wmin.x) / size.x, (min.y - wmin.y) / size.y);
    const ImVec2 uv1((max.x - wmin.x) / size.x, (max.y - wmin.y) / size.y);
    dl->AddImage(g_cache.tex.ref(), min, max, uv0, uv1);
  } else {
    drawBackground(dl, min, max, tokens().gradient->background);
  }
  dl->AddRectFilled(min, max, rgba(0, 0, 0, 0.32f));
}

}  // namespace shiba::ui
