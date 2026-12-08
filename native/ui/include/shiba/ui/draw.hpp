// Drawing helpers that stand in for the CSS the Electron app relies on:
// colours and color-mix(), multi-stop linear/radial gradients with CSS angle
// semantics, box shadows, gradient-filled rounded rectangles and text shadows.
#pragma once

#include <imgui.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace shiba::ui {

// ---- Colours --------------------------------------------------------------------

// "#rgb", "#rrggbb", "#rrggbbaa" (CSS order). Invalid input gives opaque magenta.
ImU32 hex(std::string_view css);
// rgba(r, g, b, a) with a in 0..1, like CSS.
constexpr ImU32 rgba(int r, int g, int b, float a = 1.0f) {
  return IM_COL32(r, g, b, static_cast<int>(a * 255.0f + 0.5f));
}
// CSS `color-mix(in srgb, a <t*100>%, b)`: per-channel mix in sRGB space.
ImU32 mix(ImU32 a, ImU32 b, float t);
// The same colour with its alpha multiplied by `alpha`.
ImU32 withAlpha(ImU32 c, float alpha);
// The same colour with alpha replaced.
ImU32 setAlpha(ImU32 c, float alpha);
// "#rrggbb" for a colour (alpha dropped).
std::string toHex(ImU32 c);

// ---- Gradients ------------------------------------------------------------------

struct GradientStop {
  ImU32 color;
  float pos;  // 0..1 along the gradient line
};

enum class GradientType { Linear, Radial };

// A CSS `background` gradient: linear-gradient(<angle>, stops...) or
// radial-gradient(circle at <cx>% <cy>%, stops...) with farthest-corner size.
struct Background {
  GradientType type = GradientType::Linear;
  float angleDeg = 135.0f;        // linear only; CSS: 0 = to top, 90 = to right
  ImVec2 center = {0.5f, 0.5f};   // radial only, fraction of the box
  std::vector<GradientStop> stops;
};

// Paints `bg` exactly as CSS would over the box [min, max].
void drawBackground(ImDrawList* dl, ImVec2 min, ImVec2 max, const Background& bg);
void drawLinearGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float angleDeg, std::span<const GradientStop> stops);
void drawRadialGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, ImVec2 center, std::span<const GradientStop> stops);

// A rounded rectangle filled with a two-stop linear gradient (the app's
// --accent-gradient on buttons, progress fills, active pills).
void fillRoundedGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float angleDeg, ImU32 from, ImU32 to,
                         ImDrawFlags flags = 0);

// ---- Shadows --------------------------------------------------------------------

// CSS box-shadow: <0> <offsetY> <blur> <color> (no spread). Drawn outside the box
// only, as stacked translucent rounded rectangles approximating a Gaussian.
struct Shadow {
  float offsetY = 0.0f;
  float blur = 0.0f;
  ImU32 color = 0;
};
void drawShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, const Shadow& shadow);

// Text with CSS `text-shadow: 0 1px 3px rgba(0,0,0,.35)`-style softness.
void drawTextWithShadow(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, std::string_view text,
                        const Shadow& shadow);

// Rotates the vertices added to `dl` since `vtxStart` by `radians` around `center`.
void rotateVertices(ImDrawList* dl, int vtxStart, ImVec2 center, float radians);
// Scales the vertices added since `vtxStart` around `origin`.
void scaleVertices(ImDrawList* dl, int vtxStart, ImVec2 origin, ImVec2 scale);
// Moves the vertices added since `vtxStart`.
void translateVertices(ImDrawList* dl, int vtxStart, ImVec2 delta);

}  // namespace shiba::ui
