// ImGui font loader backed by the OS glyph rasteriser (platform/glyph_raster.hpp):
// CoreText on macOS, so text has the weight, font smoothing and advances of
// native apps. Where the platform has no rasteriser, or it cannot read a face,
// the callers keep imgui_freetype for that source.
#pragma once

#include <imgui.h>

#include <optional>
#include <string>

namespace shiba::ui::fontload {

// Points `cfg` (FontData, FontNo, SizePixels and MergeMode already set) at the
// native loader and names it for it. Returns the face's box scale ((ascent +
// descent) / em, the ImGui size of one em) or nullopt, leaving `cfg` alone,
// when the native rasteriser is unavailable or cannot open the face.
// `weight` > 0 sets the variable weight axis when the face has one.
std::optional<float> useNativeLoader(ImFontConfig& cfg, const std::string& postScriptName, int weight);

// ImGui rounds font sizes to whole units before it bakes, then stretches the
// glyphs to the size a draw call asked for (AddText(font, 15.31f, ...) draws
// the 15px bake at 102%), which puts glyphs off the pixel grid and blurs them.
// For fonts on the native loader, CSS sizes therefore map to whole ImGui sizes,
// and the loader bakes each such size at the exact CSS em. Returns the ImGui
// size for `cssPx` (`box` is the font's box scale): round(cssPx * box), or a
// neighbour when another CSS size took that one, or the unrounded size when
// both neighbours are taken too.
float snapSize(const ImFont* font, float cssPx, float box);
// Forgets a font's sizes (call before removing it from the atlas).
void forgetFont(const ImFont* font);

// Glyph coverage tone for an atlas: light text on dark surfaces (dark themes)
// gets the heavier smoothing native apps give it. Takes effect for glyphs baked
// afterwards; callers discard the bakes (rebuild the fonts) when it changes.
void setLightText(ImFontAtlas* atlas, bool light);
bool lightText(const ImFontAtlas* atlas);

}  // namespace shiba::ui::fontload
