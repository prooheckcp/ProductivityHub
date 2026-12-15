// Text in CSS terms: a size, a weight, a colour, a line-height and optional
// letter-spacing, tabular digits and uppercase. The type scale lives in
// tokens().type (theme.hpp). Each line
// takes a CSS line box (size * lineHeight) with the glyphs centred in it, so
// stacked text lines up with the Electron layout.
#pragma once

#include <imgui.h>

#include <string>
#include <string_view>

namespace shiba::ui {

struct TextStyle {
  float size = 14.0f;        // body { font-size: 14px }
  int weight = 400;
  ImU32 color = 0;           // 0 = --text-primary
  float lineHeight = 1.5f;   // body { line-height: 1.5 }
  bool wrap = false;         // wrap at the available width (or wrapWidth)
  float wrapWidth = 0.0f;
  bool ellipsis = false;     // one line, cut with "…" at the available width
  float align = 0.0f;        // 0 left, 0.5 centre, 1 right within the available width
  bool shadow = false;       // --on-bg-text-shadow
  float opacity = 1.0f;
  // ---- reskin additions (keep new fields at the end: screens use positional init) ----
  float letterSpacing = 0.0f;  // CSS letter-spacing in px (negative tightens), between glyphs
  bool tabular = false;        // digits in equal-width cells (font-variant-numeric: tabular-nums)
  bool uppercase = false;      // text-transform: uppercase (ASCII letters)
};

// Lays out text as an item at the cursor.
void text(std::string_view s, const TextStyle& style = {});
// Draws one line of text with its CSS line box starting at `topLeft`. Returns its width.
float drawText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style);
// Height of `lines` CSS line boxes.
inline float lineBox(const TextStyle& s, int lines = 1) { return s.size * s.lineHeight * static_cast<float>(lines); }
// The text cut to `maxWidth` with a trailing ellipsis (text-overflow: ellipsis).
std::string ellipsize(std::string_view s, float maxWidth, float size, int weight);

// Size of one line laid out with `style` (letter-spacing, tabular digits and
// uppercase applied; no wrapping). Height is the CSS line box.
ImVec2 textSize(std::string_view s, const TextStyle& style);
// ellipsize() honouring the style's letter-spacing, tabular digits and case.
std::string ellipsize(std::string_view s, float maxWidth, const TextStyle& style);
// Equal-width digit cell for tabular figures at a size and weight.
float tabularDigitWidth(float size, int weight);

// Vertical space (margin) between blocks.
void gap(float px);

}  // namespace shiba::ui
