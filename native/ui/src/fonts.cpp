#include "shiba/ui/fonts.hpp"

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
#include <memory>
#include <unordered_map>
#include <vector>

#include "shiba/platform/fonts.hpp"

namespace shiba::ui {
namespace {

using platform::FontRole;

constexpr int kWeights[] = {400, 500, 550, 600, 650, 700};
constexpr float kBaseSize = 16.0f;  // nominal ImGui size of the primary source; only ratios matter

bool fontDebug() {
  static const bool on = std::getenv("SHIBA_FONT_DEBUG") != nullptr;
  return on;
}

// ---- Face selection (FreeType probing) ------------------------------------------

struct ResolvedFace {
  unsigned faceNo = 0;       // face index | (named instance << 16)
  float boxScale = 1.2f;     // (ascender - descender) / unitsPerEm: ImGui size per CSS px
  bool hasWeightAxis = false;
};

FT_Library probeLibrary() {
  static FT_Library lib = [] {
    FT_Library l = nullptr;
    FT_Init_FreeType(&l);
    return l;
  }();
  return lib;
}

std::string stripDot(std::string s) { return (!s.empty() && s[0] == '.') ? s.substr(1) : s; }

ResolvedFace resolveFace(const platform::MappedFile& file, const std::string& postScriptName) {
  ResolvedFace out;
  FT_Library lib = probeLibrary();
  FT_Face face = nullptr;
  if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), -1, &face) != 0) return out;
  const FT_Long faces = face->num_faces;
  FT_Done_Face(face);
  const std::string want = stripDot(postScriptName);
  for (FT_Long i = 0; i < faces; ++i) {
    if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), i, &face) != 0) continue;
    const char* ps = FT_Get_Postscript_Name(face);
    const bool match = ps != nullptr && stripDot(ps) == want;
    if (i == 0 || match) {
      out.faceNo = static_cast<unsigned>(i);
      out.boxScale = face->units_per_EM > 0
                         ? static_cast<float>(face->ascender - face->descender) / static_cast<float>(face->units_per_EM)
                         : 1.2f;
      out.hasWeightAxis = false;
      if (FT_HAS_MULTIPLE_MASTERS(face)) {
        FT_MM_Var* mm = nullptr;
        if (FT_Get_MM_Var(face, &mm) == 0) {
          for (FT_UInt a = 0; a < mm->num_axis; ++a)
            if (mm->axis[a].tag == FT_MAKE_TAG('w', 'g', 'h', 't')) out.hasWeightAxis = true;
          if (fontDebug()) {
            for (FT_UInt a = 0; a < mm->num_axis; ++a)
              std::fprintf(stderr, "[fonts]   axis %s %.0f..%.0f default %.0f\n", mm->axis[a].name,
                           mm->axis[a].minimum / 65536.0, mm->axis[a].maximum / 65536.0, mm->axis[a].def / 65536.0);
          }
          FT_Done_MM_Var(lib, mm);
        }
      }
      if (fontDebug())
        std::fprintf(stderr, "[fonts]   face %ld ps=%s match=%d boxScale=%.3f\n", static_cast<long>(i), ps ? ps : "?",
                     match ? 1 : 0, out.boxScale);
    }
    FT_Done_Face(face);
    if (match) break;
  }
  return out;
}

// ---- Variable-weight loader --------------------------------------------------------
// imgui_freetype opens every source at its default instance. For variable system
// fonts (SF on macOS) the CSS asks for in-between weights such as 550 and 650,
// which no named instance has, so this loader wraps the FreeType loader and sets
// the weight axis once the face is open. The weight travels in the source name
// ("<family>@<weight>"), the one free-form field ImFontConfig has.
//
// imgui_freetype keeps its FT_Face as the first member of the per-source data
// (ImGui_ImplFreeType_FontSrcData, imgui v1.93.1); this relies on that layout.
ImFontLoader g_varLoader;

bool varFontSrcInit(ImFontAtlas* atlas, ImFontConfig* src) {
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
    // Optical size follows the point size in CoreText/Chromium; the app's text
    // is 11-22px, so use the small ("Text") end of the axis for all of it.
    if (mm->axis[a].tag == FT_MAKE_TAG('o', 'p', 's', 'z'))
      coords[a] = std::clamp<FT_Fixed>(static_cast<FT_Fixed>(14.0 * 65536.0), mm->axis[a].minimum, mm->axis[a].maximum);
  }
  FT_Set_Var_Design_Coordinates(face, mm->num_axis, coords.data());
  FT_Done_MM_Var(face->glyph->library, mm);
  return true;
}

// ---- State ---------------------------------------------------------------------------

struct LoadedFont {
  ImFont* font = nullptr;
  float boxScale = 1.2f;
};

struct State {
  FontChoice choice = FontChoice::System;
  std::string language = "en";
  bool dirty = false;
  bool initialized = false;
  std::map<int, LoadedFont> byWeight;                 // css weight -> font
  std::unordered_map<const ImFont*, float> boxScale;  // ImFont -> ImGui size per CSS px
  std::map<std::string, std::unique_ptr<platform::MappedFile>> files;
};

State g;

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

const platform::MappedFile* mapped(const std::string& path) {
  auto it = g.files.find(path);
  if (it != g.files.end()) return it->second.get();
  auto file = platform::MappedFile::open(path);
  const platform::MappedFile* raw = file.get();
  if (file) g.files.emplace(path, std::move(file));
  return raw;
}

struct Source {
  const platform::MappedFile* file = nullptr;
  ResolvedFace face;
  std::string name;
};

std::optional<Source> sourceFor(FontRole role, int weight) {
  auto ff = platform::systemFontPath(role, weight);
  if (!ff && role != FontRole::Sans && role != FontRole::Japanese && role != FontRole::Chinese)
    ff = platform::systemFontPath(FontRole::Sans, weight);
  if (!ff) return std::nullopt;
  const platform::MappedFile* file = mapped(ff->path);
  if (file == nullptr) return std::nullopt;
  if (fontDebug()) std::fprintf(stderr, "[fonts] role %d weight %d -> %s (%s)\n", static_cast<int>(role), weight, ff->path.c_str(), ff->postScriptName.c_str());
  Source s;
  s.file = file;
  s.face = resolveFace(*file, ff->postScriptName);
  s.name = ff->postScriptName.empty() ? ff->path : ff->postScriptName;
  return s;
}

void addSource(ImFontAtlas* atlas, const Source& s, int weight, bool merge, float sizePixels, ImFont* dst) {
  ImFontConfig cfg;
  cfg.FontData = const_cast<unsigned char*>(s.file->data());
  cfg.FontDataSize = static_cast<int>(s.file->size());
  cfg.FontDataOwnedByAtlas = false;  // memory-mapped; the State owns the mapping
  cfg.FontNo = s.face.faceNo;
  cfg.MergeMode = merge;
  cfg.DstFont = merge ? dst : nullptr;
  cfg.SizePixels = sizePixels;
  // macOS does not hint; light hinting keeps 1x Windows/Linux text crisp without
  // changing advance widths.
  cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
  std::string name = s.name.substr(0, 28);
  if (s.face.hasWeightAxis) {
    name += "@" + std::to_string(weight);
    cfg.FontLoader = &g_varLoader;
  }
  std::snprintf(cfg.Name, sizeof cfg.Name, "%s", name.c_str());
  atlas->AddFont(&cfg);
}

void buildFonts() {
  ImGuiIO& io = ImGui::GetIO();
  ImFontAtlas* atlas = io.Fonts;
  for (auto& [w, lf] : g.byWeight)
    if (lf.font != nullptr) atlas->RemoveFont(lf.font);
  g.byWeight.clear();
  g.boxScale.clear();
  // Mappings are kept for the process lifetime: they cost address space, and
  // only the pages FreeType actually touched are resident.

  const FontRole primaryRole = roleFor(g.choice);
  // The browser picks the CJK fallback from the document language: Japanese
  // glyph forms for `ja`, Simplified Chinese for `zh`.
  std::vector<FontRole> cjk = {FontRole::Japanese, FontRole::Chinese};
  if (g.language == "zh") std::swap(cjk[0], cjk[1]);

  for (int weight : kWeights) {
    auto primary = sourceFor(primaryRole, weight);
    if (!primary) continue;
    const float primarySize = kBaseSize * primary->face.boxScale;
    addSource(atlas, *primary, weight, false, primarySize, nullptr);
    ImFont* f = atlas->Fonts.back();
    for (FontRole role : cjk) {
      auto src = sourceFor(role, weight >= 600 ? 600 : 400);
      if (!src) continue;
      // Scale the merged face so its em matches the primary face's em.
      addSource(atlas, *src, weight, true, kBaseSize * src->face.boxScale, f);
    }
    g.byWeight[weight] = LoadedFont{f, primary->face.boxScale};
    g.boxScale[f] = primary->face.boxScale;
  }
  if (g.byWeight.empty()) {
    // No system font at all: ImGui's built-in font keeps the app usable.
    ImFont* f = atlas->AddFontDefault();
    for (int weight : kWeights) g.byWeight[weight] = LoadedFont{f, 1.0f};
    g.boxScale[f] = 1.0f;
  }
  io.FontDefault = g.byWeight.begin()->second.font;
  ImGui::GetStyle().FontSizeBase = 14.0f * g.byWeight.begin()->second.boxScale;  // body { font-size: 14px }
  g.dirty = false;
}

}  // namespace

bool initFonts(FontChoice choice, const std::string& language) {
  g_varLoader = *ImGuiFreeType::GetFontLoader();
  g_varLoader.Name = "FreeType+wght";
  g_varLoader.FontSrcInit = varFontSrcInit;
  // A per-source loader must not carry atlas-level init/shutdown: it reuses the
  // FreeType library the atlas loader set up.
  g_varLoader.LoaderInit = nullptr;
  g_varLoader.LoaderShutdown = nullptr;
  g.choice = choice;
  g.language = language;
  buildFonts();
  g.initialized = true;
  return !g.byWeight.empty();
}

void setFontChoice(FontChoice choice) {
  if (choice != g.choice) {
    g.choice = choice;
    g.dirty = true;
  }
}

void setFontLanguage(const std::string& language) {
  const bool zhNow = language == "zh", zhBefore = g.language == "zh";
  g.language = language;
  if (zhNow != zhBefore) g.dirty = true;  // only the CJK order depends on it
}

void updateFonts() {
  if (g.initialized && g.dirty) buildFonts();
}

void shutdownFonts() {
  g.byWeight.clear();
  g.boxScale.clear();
  // The atlas is destroyed with the ImGui context; the mappings must outlive it,
  // so they are released only when the process exits.
}

ImFont* font(int cssWeight) {
  if (g.byWeight.empty()) return ImGui::GetFont();
  auto best = g.byWeight.begin();
  for (auto it = g.byWeight.begin(); it != g.byWeight.end(); ++it)
    if (std::abs(it->first - cssWeight) < std::abs(best->first - cssWeight)) best = it;
  return best->second.font;
}

float imguiSize(ImFont* f, float cssPx) {
  auto it = g.boxScale.find(f);
  return cssPx * (it != g.boxScale.end() ? it->second : 1.0f);
}

void pushFont(float cssPx, int cssWeight) {
  ImFont* f = font(cssWeight);
  ImGui::PushFont(f, imguiSize(f, cssPx));
}

void popFont() { ImGui::PopFont(); }

float glyphBoxHeight(float cssPx, int cssWeight) { return imguiSize(font(cssWeight), cssPx); }

ImVec2 textSize(std::string_view text, float cssPx, int cssWeight, float wrapWidth) {
  ImFont* f = font(cssWeight);
  const float size = imguiSize(f, cssPx);
  return f->CalcTextSizeA(size, FLT_MAX, wrapWidth > 0 ? wrapWidth : 0.0f, text.data(), text.data() + text.size());
}

}  // namespace shiba::ui
