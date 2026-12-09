// Fonts: the six AppSettings font choices mapped onto system fonts, with the
// CJK system fonts merged in so Japanese and Chinese render from the same
// ImFont. Glyphs load on demand (ImGui 1.92 dynamic atlas).
//
// Sizes are CSS pixels: pushFont(13.5f, 550) renders exactly like
// `font-size: 13.5px; font-weight: 550`. ImGui's own "font size" is the line
// height of the face, which is larger than the CSS em size; these helpers do the
// conversion, so screens should never call ImGui::PushFont with raw numbers.
#pragma once

#include <imgui.h>

#include <string>
#include <string_view>

#include "shiba/core/models.hpp"

namespace shiba::ui {

// Loads the fonts for a font choice and UI language ("en", "ja", ...). Call once
// after the ImGui context exists; later changes go through setFontChoice /
// setFontLanguage and take effect at the next updateFonts().
bool initFonts(FontChoice choice, const std::string& language);
void setFontChoice(FontChoice choice);
void setFontLanguage(const std::string& language);
// Rebuilds the fonts if the choice or language changed. Call between frames,
// before ImGui::NewFrame().
void updateFonts();
void shutdownFonts();

// The face for a CSS font-weight (400, 500, 550, 600, 650, 700). Variable system
// fonts (macOS SF) render the exact weight; static families use the nearest face.
ImFont* font(int cssWeight = 400);
// The ImGui size to pass with `f` so its em size equals `cssPx`.
float imguiSize(ImFont* f, float cssPx);

void pushFont(float cssPx, int cssWeight = 400);
void popFont();
struct FontScope {
  FontScope(float cssPx, int cssWeight = 400) { pushFont(cssPx, cssWeight); }
  ~FontScope() { popFont(); }
  FontScope(const FontScope&) = delete;
  FontScope& operator=(const FontScope&) = delete;
};

// Height of the glyph box ImGui lays a line out in (ascent + descent) for a CSS
// size. A CSS line box of `lineHeight * cssPx` centres this box (half-leading).
float glyphBoxHeight(float cssPx, int cssWeight = 400);
// Width/height of text at a CSS size and weight; wrapWidth <= 0 means no wrapping.
ImVec2 textSize(std::string_view text, float cssPx, int cssWeight = 400, float wrapWidth = 0.0f);

// ImDrawList::AddText for crisp text: the same layout (ImGui size, advances,
// '\n' line breaks), but every glyph starts on a whole device pixel and is drawn
// at its bake's own size, so atlas texels land 1:1 on the framebuffer. AddText
// accumulates fractional advances and stretches bakes between whole sizes, and
// the linear filter blurs such glyphs. Returns the widest line's width.
float addTextCrisp(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 col, std::string_view text);

}  // namespace shiba::ui
