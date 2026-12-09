#include "overlay_fonts.hpp"

#include <imgui_freetype.h>
#include <imgui_internal.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <vector>

#include "../font_loader_native.hpp"
#include "shiba/platform/fonts.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::overlay {
namespace {

using platform::FontRole;

constexpr int kWeights[] = {400, 650, 700};
constexpr float kBaseSize = 16.0f;

struct Face {
  unsigned faceNo = 0;
  float boxScale = 1.2f;
  bool weightAxis = false;
};

// Same face probing as ui/src/fonts.cpp (kept private there).
Face probe(const platform::MappedFile& file, const std::string& postScriptName) {
  static FT_Library lib = [] {
    FT_Library l = nullptr;
    FT_Init_FreeType(&l);
    return l;
  }();
  Face out;
  FT_Face face = nullptr;
  if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), -1, &face) != 0) return out;
  const FT_Long faces = face->num_faces;
  FT_Done_Face(face);
  auto strip = [](std::string s) { return (!s.empty() && s[0] == '.') ? s.substr(1) : s; };
  const std::string want = strip(postScriptName);
  for (FT_Long i = 0; i < faces; ++i) {
    if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), i, &face) != 0) continue;
    const char* ps = FT_Get_Postscript_Name(face);
    const bool match = ps != nullptr && strip(ps) == want;
    if (i == 0 || match) {
      out.faceNo = static_cast<unsigned>(i);
      out.boxScale = face->units_per_EM > 0
                         ? static_cast<float>(face->ascender - face->descender) / static_cast<float>(face->units_per_EM)
                         : 1.2f;
      out.weightAxis = false;
      FT_MM_Var* mm = nullptr;
      if (FT_HAS_MULTIPLE_MASTERS(face) && FT_Get_MM_Var(face, &mm) == 0) {
        for (FT_UInt a = 0; a < mm->num_axis; ++a)
          if (mm->axis[a].tag == FT_MAKE_TAG('w', 'g', 'h', 't')) out.weightAxis = true;
        FT_Done_MM_Var(lib, mm);
      }
    }
    FT_Done_Face(face);
    if (match) break;
  }
  return out;
}

// Variable-weight loader, as in ui/src/fonts.cpp: the weight travels in the
// source name ("<family>@<weight>") and is applied once FreeType opened the face.
ImFontLoader g_loader;
bool g_loaderReady = false;

bool varSrcInit(ImFontAtlas* atlas, ImFontConfig* src) {
  if (!ImGuiFreeType::GetFontLoader()->FontSrcInit(atlas, src)) return false;
  const char* at = std::strrchr(src->Name, '@');
  if (at == nullptr || src->FontLoaderData == nullptr) return true;
  const double weight = std::atof(at + 1);
  FT_Face face = *static_cast<FT_Face*>(src->FontLoaderData);
  if (face == nullptr || !FT_HAS_MULTIPLE_MASTERS(face)) return true;
  FT_MM_Var* mm = nullptr;
  if (FT_Get_MM_Var(face, &mm) != 0) return true;
  std::vector<FT_Fixed> coords(mm->num_axis);
  for (FT_UInt a = 0; a < mm->num_axis; ++a) {
    coords[a] = mm->axis[a].def;
    if (mm->axis[a].tag == FT_MAKE_TAG('w', 'g', 'h', 't'))
      coords[a] = std::clamp<FT_Fixed>(static_cast<FT_Fixed>(weight * 65536.0), mm->axis[a].minimum, mm->axis[a].maximum);
    if (mm->axis[a].tag == FT_MAKE_TAG('o', 'p', 's', 'z'))
      coords[a] = std::clamp<FT_Fixed>(static_cast<FT_Fixed>(14.0 * 65536.0), mm->axis[a].minimum, mm->axis[a].maximum);
  }
  FT_Set_Var_Design_Coordinates(face, mm->num_axis, coords.data());
  FT_Done_MM_Var(face->glyph->library, mm);
  return true;
}

struct State {
  std::map<int, ImFont*> byWeight;
  std::set<const ImFont*> snapped;  // primary on the native loader (fontload::snapSize)
  std::map<const ImFont*, float> boxScale;
  std::map<std::string, std::unique_ptr<platform::MappedFile>> files;  // process lifetime
};
State g;

const platform::MappedFile* mapped(const std::string& path) {
  auto it = g.files.find(path);
  if (it != g.files.end()) return it->second.get();
  auto file = platform::MappedFile::open(path);
  const platform::MappedFile* raw = file.get();
  if (file) g.files.emplace(path, std::move(file));
  return raw;
}

FontRole roleFor(FontChoice c) {
  switch (c) {
    case FontChoice::System: return FontRole::Sans;
    case FontChoice::Serif: return FontRole::Serif;
    case FontChoice::Rounded: return FontRole::Rounded;
    case FontChoice::Mono: return FontRole::Mono;
    case FontChoice::Comic: return FontRole::Comic;
    case FontChoice::Arial: return FontRole::Arial;
  }
  return FontRole::Sans;
}

struct Source {
  const platform::MappedFile* file = nullptr;
  Face face;
  std::string name;
  std::string postScriptName;
};

std::optional<Source> sourceFor(FontRole role, int weight) {
  auto ff = platform::systemFontPath(role, weight);
  if (!ff && role != FontRole::Sans && role != FontRole::Japanese && role != FontRole::Chinese)
    ff = platform::systemFontPath(FontRole::Sans, weight);
  if (!ff) return std::nullopt;
  const platform::MappedFile* file = mapped(ff->path);
  if (file == nullptr) return std::nullopt;
  Source s;
  s.file = file;
  s.face = probe(*file, ff->postScriptName);
  s.name = ff->postScriptName.empty() ? ff->path : ff->postScriptName;
  s.postScriptName = ff->postScriptName;
  return s;
}

// Same loader choice as ui/src/fonts.cpp: the OS rasteriser where there is one
// (CoreText on macOS), else FreeType. Returns the source's box scale.
float addSource(ImFontAtlas* atlas, const Source& s, int weight, ImFont* mergeInto, bool* native = nullptr) {
  ImFontConfig cfg;
  cfg.FontData = const_cast<unsigned char*>(s.file->data());
  cfg.FontDataSize = static_cast<int>(s.file->size());
  cfg.FontDataOwnedByAtlas = false;
  cfg.FontNo = s.face.faceNo;
  cfg.MergeMode = mergeInto != nullptr;
  cfg.DstFont = mergeInto;
  float box = s.face.boxScale;
  if (auto nativeBox = fontload::useNativeLoader(cfg, s.postScriptName, weight)) {
    box = *nativeBox;
    if (native) *native = true;
  } else {
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
    std::string name = s.name.substr(0, 28);
    if (s.face.weightAxis) {
      name += "@" + std::to_string(weight);
      cfg.FontLoader = &g_loader;
    }
    std::snprintf(cfg.Name, sizeof cfg.Name, "%s", name.c_str());
  }
  cfg.SizePixels = kBaseSize * box;
  atlas->AddFont(&cfg);
  return box;
}

}  // namespace

void buildOverlayFonts(FontChoice choice, const std::string& language) {
  if (!g_loaderReady) {
    g_loader = *ImGuiFreeType::GetFontLoader();
    g_loader.Name = "FreeType+wght";
    g_loader.FontSrcInit = varSrcInit;
    g_loader.LoaderInit = nullptr;
    g_loader.LoaderShutdown = nullptr;
    g_loaderReady = true;
  }
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  // The overlay draws in the theme's text colours: light ones on dark themes.
  fontload::setLightText(atlas, tokens().dark);
  for (auto& [w, f] : g.byWeight) {
    if (f == nullptr || g.boxScale.count(f) == 0) continue;  // one font can serve several weights
    fontload::forgetFont(f);
    g.boxScale.erase(f);
    atlas->RemoveFont(f);
  }
  g.byWeight.clear();
  g.boxScale.clear();
  g.snapped.clear();
  std::vector<FontRole> cjk = {FontRole::Japanese, FontRole::Chinese};
  if (language == "zh") std::swap(cjk[0], cjk[1]);
  for (int weight : kWeights) {
    auto primary = sourceFor(roleFor(choice), weight);
    if (!primary) continue;
    bool native = false;
    const float box = addSource(atlas, *primary, weight, nullptr, &native);
    ImFont* f = atlas->Fonts.back();
    if (native) g.snapped.insert(f);
    for (FontRole role : cjk)
      if (auto src = sourceFor(role, weight >= 600 ? 600 : 400)) addSource(atlas, *src, weight, f);
    g.byWeight[weight] = f;
    g.boxScale[f] = box;
  }
  if (g.byWeight.empty()) {
    ImFont* f = atlas->AddFontDefault();
    for (int weight : kWeights) g.byWeight[weight] = f;
    g.boxScale[f] = 1.0f;
  }
  ImGui::GetIO().FontDefault = g.byWeight.begin()->second;
  ImGui::GetStyle().FontSizeBase = ovSize(g.byWeight.begin()->second, 14.0f);
}

void releaseOverlayFonts() {
  for (auto& [f, box] : g.boxScale) fontload::forgetFont(f);
  g.byWeight.clear();
  g.boxScale.clear();
  g.snapped.clear();
}

ImFont* ovFont(int cssWeight) {
  if (g.byWeight.empty()) return ImGui::GetFont();
  auto best = g.byWeight.begin();
  for (auto it = g.byWeight.begin(); it != g.byWeight.end(); ++it)
    if (std::abs(it->first - cssWeight) < std::abs(best->first - cssWeight)) best = it;
  // Bake at the overlay framebuffer's density (see ui::font()).
  best->second->CurrentRasterizerDensity = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  return best->second;
}

namespace {
float boxOf(const ImFont* f) {
  auto it = g.boxScale.find(f);
  return it != g.boxScale.end() ? it->second : 1.0f;
}
}  // namespace

float ovSize(ImFont* f, float cssPx) {
  return g.snapped.count(f) != 0 ? fontload::snapSize(f, cssPx, boxOf(f)) : cssPx * boxOf(f);
}

ImVec2 ovTextSize(std::string_view s, float cssPx, int weight) {
  ImFont* f = ovFont(weight);
  return f->CalcTextSizeA(ovSize(f, cssPx), FLT_MAX, 0.0f, s.data(), s.data() + s.size());
}

void ovDrawText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, float cssPx, int weight, ImU32 color,
                float lineHeight, float letterSpacingPx) {
  ImFont* f = ovFont(weight);
  const float size = ovSize(f, cssPx);
  // The glyph box (ascent + descent) sits centred in the CSS line box.
  const float y = std::round(topLeft.y + (cssPx * lineHeight - cssPx * boxOf(f)) * 0.5f);
  if (letterSpacingPx == 0.0f) {
    addTextCrisp(dl, f, size, ImVec2(std::round(topLeft.x), y), color, s);
    return;
  }
  float x = topLeft.x;
  const char* p = s.data();
  const char* end = s.data() + s.size();
  while (p < end) {
    unsigned int c = 0;
    const int n = ImTextCharFromUtf8(&c, p, end);
    if (n <= 0) break;
    const std::string_view one(p, static_cast<size_t>(n));
    x += addTextCrisp(dl, f, size, ImVec2(x, y), color, one) + letterSpacingPx;
    p += n;
  }
}

std::string ovEllipsize(std::string_view s, float maxWidth, float cssPx, int weight) {
  if (ovTextSize(s, cssPx, weight).x <= maxWidth) return std::string(s);
  const std::string ell = "\xE2\x80\xA6";
  size_t n = s.size();
  while (n > 0) {
    --n;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    std::string cand = std::string(s.substr(0, n)) + ell;
    if (ovTextSize(cand, cssPx, weight).x <= maxWidth) return cand;
  }
  return ell;
}

}  // namespace shiba::ui::overlay
