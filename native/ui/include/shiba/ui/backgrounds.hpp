// The cached window background (ui/src/backgrounds.cpp). The drawing entry
// points stay in theme.hpp: drawAppBackground() and drawSidebarBackground().
//
// What drawAppBackground(dl, min, max) paints:
//   1. the theme's static background image, one textured quad. For colour themes
//      that is the "mesh/aurora" look (base gradient in the theme's hues, 3-4
//      large soft colour fields, a gentle vignette, ~3% film grain); for effect
//      themes it is the sky/base under the scene, with soft atmospheric fields.
//      The image is rendered on the CPU once into a texture at window pixel size
//      and re-rendered only when the theme or the window size changes (a live
//      resize stretches the old image and re-renders once the size settles).
//   2. the effect theme's animated scene, if any (theme_scenes.hpp).
//
// For the glass (blur) system:
//   - Get the background by calling drawAppBackground(dl, windowMin, windowMax)
//     into your own draw list / render target. Calling it more than once in the
//     same frame is fine: the scene advances once and later calls replay the
//     first call's geometry (mapped onto the new rectangle).
//   - Re-blur when appBackgroundVersion() or sceneFrameCounter()
//     (theme_scenes.hpp) changes. With a colour theme neither changes while the
//     window just sits there, so a cached blur stays valid indefinitely.
//   - appBackgroundImage() gives the raw static image if you only need that
//     (no scene), e.g. to blur it once on the CPU or GPU yourself.
#pragma once

#include <imgui.h>

#include <cstdint>

namespace shiba::ui {

struct AppBackgroundImage {
  ImTextureRef texture;  // valid only when `valid`
  int widthPx = 0;       // texture size in pixels (may be below the window's
  int heightPx = 0;      // pixel size on very large windows)
  bool valid = false;    // false before the first drawAppBackground()
};

// The current cached image (as of the last drawAppBackground call). It covers
// the whole window: uv (0,0) at the window's top-left, (1,1) at bottom-right.
AppBackgroundImage appBackgroundImage();

// Incremented every time the cached image is re-rendered.
uint64_t appBackgroundVersion();

// True when drawAppBackground() paints the full wallpaper (wallpaper mode: the
// interface is hidden); false for the quiet canvas (glow / scrimmed scene).
// Part of the backdrop cache key (glass.cpp).
bool appBackgroundFullStrength();

struct Gradient;
// A theme's static background (the same image the window uses: dark base, colour
// glows, vignette, grain) in a small box: Settings / onboarding swatches. Cached
// per theme.
void drawThemeSwatch(ImDrawList* dl, ImVec2 min, ImVec2 max, const Gradient& g);
// The dark grade bright animated themes get over their scene (a no-op for the
// others). drawAppBackground() applies it; swatches apply it over their preview
// with `strength` > 1 (the preview paints its own undimmed sky).
void drawThemeGrade(ImDrawList* dl, ImVec2 min, ImVec2 max, const Gradient& g, float strength = 1.0f);

}  // namespace shiba::ui
