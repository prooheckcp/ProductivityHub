// Glyph rasterisation by the OS text engine. On macOS this is CoreText, so the
// UI's text gets the same weight, font smoothing and advances as native apps
// (FreeType renders noticeably thinner glyphs there). Elsewhere `create`
// returns nullptr and the UI keeps rasterising with FreeType.
//
// Units: "points" are the UI's logical pixels (1 CSS px); "device pixels" are
// points times the rasteriser density (2 on Retina).
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace shiba::platform {

// One glyph's coverage bitmap, in device pixels. The pen origin sits on a
// device pixel corner on the baseline; the bitmap's top-left corner is at
// (left, -top) from it (y grows downwards).
struct GlyphBitmap {
  int width = 0;
  int height = 0;
  int left = 0;
  int top = 0;
  std::vector<unsigned char> alpha;  // width * height, row-major, 0 = empty
};

// A face at one size and density, ready to rasterise.
class NativeGlyphSize {
 public:
  virtual ~NativeGlyphSize() = default;
  virtual float ascent() const = 0;   // points above the baseline (> 0)
  virtual float descent() const = 0;  // points below the baseline (> 0)
  // Unrounded advance in points, as CoreText lays the glyph out.
  virtual float advance(unsigned glyph) const = 0;
  // Coverage of one glyph with font smoothing. CoreText dilates light text on
  // dark backgrounds more than dark text on light ones; `lightText` picks which
  // of the two the coverage reproduces. False when the glyph has no outline to
  // draw (space); `out` is then empty.
  virtual bool rasterize(unsigned glyph, bool lightText, GlyphBitmap& out) = 0;
};

class NativeGlyphFace {
 public:
  virtual ~NativeGlyphFace() = default;

  // Opens a face from font file bytes. The bytes must stay valid and unchanged
  // for the rest of the process (a memory-mapped font file): the parsed file is
  // cached by address and size, and faces read from it lazily. The face
  // is picked by PostScript name when given (a leading '.' is ignored; a name
  // cut short matches by prefix), else by `faceIndex`. `weight` > 0 sets the
  // variable weight axis ('wght'), when the face has one. Returns nullptr when
  // the platform has no native rasteriser or cannot read the data.
  static std::unique_ptr<NativeGlyphFace> create(const void* data, size_t size, int faceIndex,
                                                 const std::string& postScriptName, float weight);

  // Glyph id for a Unicode code point; 0 when the face has none.
  virtual unsigned glyphIndex(char32_t codepoint) const = 0;
  virtual unsigned glyphCount() const = 0;
  // (ascent + descent) / em size: the em's share of the line box.
  virtual float boxScale() const = 0;
  // `emPoints` is the em size in points, `density` the device pixels per point.
  // Variable faces set their optical size axis from emPoints, as CoreText does.
  virtual std::unique_ptr<NativeGlyphSize> sized(float emPoints, float density) const = 0;
};

}  // namespace shiba::platform
