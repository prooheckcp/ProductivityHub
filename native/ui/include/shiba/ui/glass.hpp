// Frosted glass (native/DESIGN.md "Glass").
//
// The window background (drawAppBackground: theme gradient + animated scene) is
// rendered by the app into an off-screen texture, then a blurred copy is built
// from it (downsample chain + Kawase passes, at 1/8 of the window in points).
// Glass panels sample that blurred copy at their own screen rectangle, then add
// a tint, a 1px inner top highlight, a hairline border and soft layered shadows.
//
// Re-rendering happens only when the background changes: theme switch, resize,
// or a new animated-scene frame. A static theme costs nothing per frame (the
// main pass draws the cached background as one textured quad).
//
//   ui::glassPanel(dl, min, max);                              // a card-tint panel
//   ui::glassPanel(dl, min, max, {.level = ui::GlassLevel::Raised, .rounding = 12});
//
// For laid-out content use beginCard/endCard (card.hpp), which is glass, or
// beginGlassCard/endGlassCard there (the same thing without the hover lift).
#pragma once

#include <imgui.h>

namespace shiba::ui {

enum class GlassLevel {
  Card,    // tokens().glassTint: cards, panels, list containers
  Raised,  // tokens().glassTintRaised: popovers, menus, toasts, modals, tooltips
  Chrome,  // tokens().glassTintChrome: sidebar, floating pills over the wallpaper
};

struct GlassStyle {
  GlassLevel level = GlassLevel::Card;
  float rounding = -1.0f;   // < 0: tokens().radiusLg
  ImDrawFlags flags = 0;    // corner flags (ImDrawFlags_Round*)
  ImU32 tint = 0;           // 0: the level's tint
  float opacity = 1.0f;     // fades the whole panel (entrance/exit animations)
  bool shadow = true;       // glassShadowNear + glassShadowFar
  float elevation = 0.0f;   // 0..1 extra far shadow (hover lift)
  bool highlight = true;    // 1px inner top highlight
  bool border = true;       // hairline outer border
};

// Draws a glass panel into `dl` over [min, max] (screen coordinates).
void glassPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, const GlassStyle& style = {});
// Only the blurred backdrop, clipped to a rounded box (no tint/border/shadow).
// Returns false (and draws nothing) when no blurred backdrop is available.
bool drawBlurredBackdrop(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float alpha = 1.0f, ImDrawFlags flags = 0);
// The 1px inner top highlight on its own (fades out over the top ~12px).
void drawInnerHighlight(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 color, ImDrawFlags flags = 0);
// The two layered glass shadows for a box (near + far, far scaled by 1 + elevation).
void drawGlassShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float opacity = 1.0f, float elevation = 0.0f);

// ---- Backdrop ------------------------------------------------------------------------

// Draws the window background into `dl` (normally the background draw list) and
// feeds the glass system. Use instead of drawAppBackground() for full-window
// backgrounds. Without a glass backend (tests, overlay) it falls back to
// drawAppBackground().
void drawBackdrop(ImDrawList* dl, ImVec2 min, ImVec2 max);
// Forces the next drawBackdrop() to re-render (e.g. a background asset changed
// in a way the glass system cannot see).
void invalidateBackdrop();
// True when this frame has a blurred backdrop (drawBackdrop() ran and a backend exists).
bool backdropBlurAvailable();

// ---- Backend hooks (app/src/main.cpp) ------------------------------------------------
namespace glass_backend {

struct Targets {
  ImTextureID sharp = ImTextureID_Invalid;    // window-sized copy of the background
  ImTextureID blurred = ImTextureID_Invalid;  // low-resolution blurred copy
  ImVec2 pixelSize = ImVec2(0, 0);            // size of `sharp` in pixels
};

// Call each frame before ImGui::NewFrame() (cheap). Invalid textures disable glass.
void setTargets(const Targets& targets);
// After ImGui::Render(): the draw data to render into `sharp` (then blur), or
// nullptr when the background did not change this frame.
ImDrawData* pendingBackdrop();
// Call after rendering and blurring the pending backdrop.
void backdropRendered();
// Releases the glass system's draw list; call before ImGui::DestroyContext().
void shutdown();

}  // namespace glass_backend

}  // namespace shiba::ui
