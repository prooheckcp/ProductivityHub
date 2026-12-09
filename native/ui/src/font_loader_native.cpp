#include "font_loader_native.hpp"

#include <imgui_internal.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

#include "shiba/platform/glyph_raster.hpp"

namespace shiba::ui::fontload {
namespace {

using platform::GlyphBitmap;
using platform::NativeGlyphFace;
using platform::NativeGlyphSize;

// Faces stay open for the process lifetime: a handful per font choice, and the
// font bytes they read are memory-mapped for as long anyway. The name carries
// the PostScript name and weight ("<ps>@<weight>"), the one free-form field of
// ImFontConfig, so a source can reopen its face after an atlas reload.
using FaceKey = std::tuple<const void*, unsigned, std::string>;
std::map<FaceKey, std::shared_ptr<NativeGlyphFace>> g_faces;
std::map<const ImFontAtlas*, bool> g_lightText;

// Per font: whole ImGui size -> CSS em, and CSS size (1/100 px) -> ImGui size.
struct SizeTable {
  std::map<int, float> em;
  std::map<int, int> imgui;
};
std::map<const ImFont*, SizeTable> g_sizes;

const float* registeredEm(const ImFont* font, float size) {
  auto it = g_sizes.find(font);
  if (it == g_sizes.end()) return nullptr;
  const int r = static_cast<int>(size);
  if (static_cast<float>(r) != size) return nullptr;
  auto e = it->second.em.find(r);
  return e != it->second.em.end() ? &e->second : nullptr;
}

std::shared_ptr<NativeGlyphFace> openFace(const void* data, size_t size, unsigned faceNo, const char* name) {
  FaceKey key{data, faceNo, name};
  auto it = g_faces.find(key);
  if (it != g_faces.end()) return it->second;
  std::string ps = name;
  int weight = 0;
  if (const size_t at = ps.rfind('@'); at != std::string::npos) {
    weight = std::atoi(ps.c_str() + at + 1);
    ps.resize(at);
  }
  std::shared_ptr<NativeGlyphFace> face =
      NativeGlyphFace::create(data, size, static_cast<int>(faceNo & 0xFFFF), ps, static_cast<float>(weight));
  if (face) g_faces.emplace(std::move(key), face);
  return face;
}

// SHIBA_FONT_DEBUG: glyph bake cost, printed every 100 glyphs.
struct BakeStats {
  bool on = std::getenv("SHIBA_FONT_DEBUG") != nullptr;
  int glyphs = 0;
  double ms = 0;
} g_stats;

struct SrcData {
  std::shared_ptr<NativeGlyphFace> face;
};

// Per (source, baked size): lives in the buffer ImGui allocates for it.
struct BakedData {
  NativeGlyphSize* size;
};

bool srcInit(ImFontAtlas*, ImFontConfig* src) {
  auto face = openFace(src->FontData, static_cast<size_t>(src->FontDataSize), src->FontNo, src->Name);
  if (!face) return false;
  src->FontLoaderData = new SrcData{std::move(face)};
  return true;
}

void srcDestroy(ImFontAtlas*, ImFontConfig* src) {
  delete static_cast<SrcData*>(src->FontLoaderData);
  src->FontLoaderData = nullptr;
}

NativeGlyphFace& faceOf(const ImFontConfig* src) { return *static_cast<SrcData*>(src->FontLoaderData)->face; }

int glyphIndexFromCodepoint(ImFontAtlas*, ImFontConfig* src, ImWchar codepoint) {
  return static_cast<int>(faceOf(src).glyphIndex(static_cast<char32_t>(codepoint)));
}

bool containsGlyph(ImFontAtlas*, ImFontConfig* src, int glyph) {
  return glyph > 0 && static_cast<unsigned>(glyph) < faceOf(src).glyphCount();
}

// Same size rules as imgui_freetype: a merged source with its own SizePixels is
// scaled relative to the primary; ImGui's size is the line box (ascent +
// descent), so the em is that over the box scale.
bool bakedInit(ImFontAtlas*, ImFontConfig* src, ImFontBaked* baked, void* data) {
  float size = baked->Size;
  const float refSize = baked->OwnerFont->Sources[0]->SizePixels;
  if (src->MergeMode && src->SizePixels != 0.0f) size *= src->SizePixels / refSize;
  size *= src->ExtraSizeScale;
  NativeGlyphFace& face = faceOf(src);
  const float density = src->RasterizerDensity * baked->RasterizerDensity;
  // Every source of a font shares the em (see snapSize).
  const float* em = registeredEm(baked->OwnerFont, baked->Size);
  auto sized = face.sized(em ? *em * src->ExtraSizeScale : size / face.boxScale(), density);
  auto* bd = new (data) BakedData{sized.release()};
  if (!src->MergeMode && bd->size != nullptr) {
    const float scale = 1.0f / src->ExtraSizeScale;
    baked->Ascent = ImRoundSigned64(bd->size->ascent() * scale * density) / density;
    baked->Descent = ImRoundSigned64(-bd->size->descent() * scale * density) / density;
  }
  return true;
}

void bakedDestroy(ImFontAtlas*, ImFontConfig*, ImFontBaked*, void* data) {
  auto* bd = static_cast<BakedData*>(data);
  delete bd->size;
  bd->size = nullptr;
}

bool loadGlyph(ImFontAtlas* atlas, ImFontConfig* src, ImFontBaked* baked, void* data, int glyph, ImFontGlyph* out,
               float* outAdvance) {
  NativeGlyphSize* sz = static_cast<BakedData*>(data)->size;
  if (sz == nullptr) return false;
  const float density = src->RasterizerDensity * baked->RasterizerDensity;
  // Advances land on whole device pixels, as hinted FreeType advances did:
  // ImGui adds them up without snapping, and a glyph quad off the pixel grid
  // would be resampled (blurred) by the linear filter.
  const float advance = std::round(sz->advance(static_cast<unsigned>(glyph)) * density) / density;
  if (outAdvance != nullptr) {
    *outAdvance = advance;
    return true;
  }
  out->AdvanceX = advance;

  GlyphBitmap bm;
  const auto t0 = std::chrono::steady_clock::now();
  const bool drawn = sz->rasterize(static_cast<unsigned>(glyph), lightText(atlas), bm);
  if (g_stats.on) {
    g_stats.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (++g_stats.glyphs % 100 == 0)
      std::fprintf(stderr, "[fonts] CoreText: %d glyphs rasterised in %.1f ms\n", g_stats.glyphs, g_stats.ms);
  }
  if (!drawn) return true;  // blank (space)
  const int w = bm.width, h = bm.height;
  ImFontAtlasRectId pack = ImFontAtlasPackAddRect(atlas, w, h);
  if (pack == ImFontAtlasRectId_Invalid) {
    IM_ASSERT(pack != ImFontAtlasRectId_Invalid && "Out of texture memory.");
    return false;
  }
  ImTextureRect* r = ImFontAtlasPackGetRect(atlas, pack);

  const float refSize = baked->OwnerFont->Sources[0]->SizePixels;
  const float offsetsScale = refSize != 0.0f ? baked->Size / refSize : 1.0f;
  const float offX = ImFloor(src->GlyphOffset.x * offsetsScale + 0.5f);
  const float offY = ImFloor(src->GlyphOffset.y * offsetsScale + 0.5f) + baked->Ascent;
  const float recip = 1.0f / density;
  out->X0 = static_cast<float>(bm.left) * recip + offX;
  out->Y0 = static_cast<float>(-bm.top) * recip + offY;
  out->X1 = static_cast<float>(bm.left + w) * recip + offX;
  out->Y1 = static_cast<float>(-bm.top + h) * recip + offY;
  out->Visible = true;
  out->Colored = false;
  out->PackId = pack;
  ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, src, out, r, bm.alpha.data(), ImTextureFormat_Alpha8, w);
  return true;
}

const ImFontLoader* loader() {
  static const ImFontLoader l = [] {
    ImFontLoader x;
    x.Name = "CoreText";
    x.FontSrcInit = srcInit;
    x.FontSrcDestroy = srcDestroy;
    x.FontSrcGetGlyphIndexFromCodepoint = glyphIndexFromCodepoint;
    x.FontSrcContainsGlyph = containsGlyph;
    x.FontBakedInit = bakedInit;
    x.FontBakedDestroy = bakedDestroy;
    x.FontBakedLoadGlyph = loadGlyph;
    x.FontBakedSrcLoaderDataSize = sizeof(BakedData);
    return x;
  }();
  return &l;
}

}  // namespace

std::optional<float> useNativeLoader(ImFontConfig& cfg, const std::string& postScriptName, int weight) {
  // SHIBA_FONT_RASTER=freetype keeps FreeType everywhere (comparisons, bisecting).
  static const bool off = [] {
    const char* e = std::getenv("SHIBA_FONT_RASTER");
    return e != nullptr && std::strcmp(e, "freetype") == 0;
  }();
  if (off || cfg.FontData == nullptr) return std::nullopt;
  char name[sizeof cfg.Name];
  // Name holds 39 chars: keep "@<weight>" whole and cut the PostScript name.
  const std::string suffix = "@" + std::to_string(weight);
  std::snprintf(name, sizeof name, "%s%s", postScriptName.substr(0, sizeof name - 1 - suffix.size()).c_str(),
                suffix.c_str());
  const auto t0 = std::chrono::steady_clock::now();
  auto face = openFace(cfg.FontData, static_cast<size_t>(cfg.FontDataSize), cfg.FontNo, name);
  if (g_stats.on)
    std::fprintf(stderr, "[fonts] CoreText: open %s %.2f ms%s\n", name,
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), face ? "" : " FAILED");
  if (!face) return std::nullopt;
  std::memcpy(cfg.Name, name, sizeof name);
  cfg.FontLoader = loader();
  cfg.FontLoaderFlags = 0;
  return face->boxScale();
}

float snapSize(const ImFont* font, float cssPx, float box) {
  const float exact = cssPx * box;
  if (!(cssPx > 0.0f) || exact > IMGUI_FONT_SIZE_MAX) return exact;
  SizeTable& t = g_sizes[font];
  const int key = static_cast<int>(std::lround(cssPx * 100.0f));
  if (auto it = t.imgui.find(key); it != t.imgui.end()) return static_cast<float>(it->second);
  const int r0 = std::max(1, static_cast<int>(std::lround(exact)));
  // Nearest whole size first, then the neighbour on the side of the exact size.
  const int alt = static_cast<float>(r0) < exact ? r0 + 1 : r0 - 1;
  for (int r : {r0, alt}) {
    if (r < 1 || t.em.count(r) != 0) continue;
    t.em[r] = cssPx;
    t.imgui[key] = r;
    return static_cast<float>(r);
  }
  return exact;  // crowded (sizes animating): ImGui stretches the nearest bake
}

void forgetFont(const ImFont* font) { g_sizes.erase(font); }

void setLightText(ImFontAtlas* atlas, bool light) { g_lightText[atlas] = light; }

bool lightText(const ImFontAtlas* atlas) {
  auto it = g_lightText.find(atlas);
  return it != g_lightText.end() && it->second;
}

}  // namespace shiba::ui::fontload
