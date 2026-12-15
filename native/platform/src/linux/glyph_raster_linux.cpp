// No native glyph rasteriser here: the UI keeps FreeType (see glyph_raster.hpp).
#include "shiba/platform/glyph_raster.hpp"

namespace shiba::platform {

std::unique_ptr<NativeGlyphFace> NativeGlyphFace::create(const void*, size_t, int, const std::string&, float) {
  return nullptr;
}

}  // namespace shiba::platform
