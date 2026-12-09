#include "shiba/ui/fonts.hpp"

#include <imgui_freetype.h>
#include <imgui_internal.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <memory>
#include <unordered_map>
#include <vector>

#include "font_loader_native.hpp"
#include "shiba/platform/fonts.hpp"
#include "shiba/ui/theme.hpp"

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
// Glyphs are rasterised by the OS where the platform offers it (CoreText on
// macOS: see font_loader_native.hpp), else by FreeType. FreeType still probes
// every face here: face index in a collection and whether it has a weight axis.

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
  bool native = false;  // some source uses the native rasteriser
  std::set<const ImFont*> snapped;  // primary on the native loader: whole ImGui sizes (fontload::snapSize)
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
  std::string postScriptName;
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
  s.postScriptName = ff->postScriptName;
  return s;
}

// Adds one source and returns its box scale (ImGui size of one em). Each
// source's SizePixels is kBaseSize ems, so merged faces match the primary's em.
float addSource(ImFontAtlas* atlas, const Source& s, int weight, bool merge, ImFont* dst, bool* native = nullptr) {
  ImFontConfig cfg;
  cfg.FontData = const_cast<unsigned char*>(s.file->data());
  cfg.FontDataSize = static_cast<int>(s.file->size());
  cfg.FontDataOwnedByAtlas = false;  // memory-mapped; the State owns the mapping
  cfg.FontNo = s.face.faceNo;
  cfg.MergeMode = merge;
  cfg.DstFont = merge ? dst : nullptr;
  float box = s.face.boxScale;
  if (auto nativeBox = fontload::useNativeLoader(cfg, s.postScriptName, weight)) {
    box = *nativeBox;
    g.native = true;
    if (native) *native = true;
  } else {
    // macOS does not hint; light hinting keeps 1x Windows/Linux text crisp without
    // changing advance widths.
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
    std::string name = s.name.substr(0, 28);
    if (s.face.hasWeightAxis) {
      name += "@" + std::to_string(weight);
      cfg.FontLoader = &g_varLoader;
    }
    std::snprintf(cfg.Name, sizeof cfg.Name, "%s", name.c_str());
  }
  cfg.SizePixels = kBaseSize * box;
  if (fontDebug())
    std::fprintf(stderr, "[fonts]   + %s loader=%s box=%.3f (freetype %.3f)\n", cfg.Name,
                 cfg.FontLoader ? cfg.FontLoader->Name : "atlas", box, s.face.boxScale);
  atlas->AddFont(&cfg);
  return box;
}

void buildFonts() {
  ImGuiIO& io = ImGui::GetIO();
  ImFontAtlas* atlas = io.Fonts;
  for (auto& [w, lf] : g.byWeight) {
    if (lf.font == nullptr || g.boxScale.count(lf.font) == 0) continue;  // one font can serve several weights
    fontload::forgetFont(lf.font);
    g.boxScale.erase(lf.font);
    atlas->RemoveFont(lf.font);
  }
  g.byWeight.clear();
  g.boxScale.clear();
  g.snapped.clear();
  g.native = false;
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
    bool native = false;
    const float box = addSource(atlas, *primary, weight, false, nullptr, &native);
    ImFont* f = atlas->Fonts.back();
    if (native) g.snapped.insert(f);
    for (FontRole role : cjk) {
      auto src = sourceFor(role, weight >= 600 ? 600 : 400);
      if (!src) continue;
      addSource(atlas, *src, weight, true, f);
    }
    g.byWeight[weight] = LoadedFont{f, box};
    g.boxScale[f] = box;
  }
  if (g.byWeight.empty()) {
    // No system font at all: ImGui's built-in font keeps the app usable.
    ImFont* f = atlas->AddFontDefault();
    for (int weight : kWeights) g.byWeight[weight] = LoadedFont{f, 1.0f};
    g.boxScale[f] = 1.0f;
  }
  io.FontDefault = g.byWeight.begin()->second.font;
  // Claim whole ImGui sizes for the type scale first, so the common sizes get
  // their nearest one whatever screen draws first.
  if (!g.snapped.empty()) {
    const TypeScale& ts = tokens().type;
    for (const TextStyle* st : {&ts.body, &ts.secondary, &ts.caption, &ts.label, &ts.heading, &ts.subheading, &ts.bodyStrong,
                                &ts.button, &ts.statSmall, &ts.stat, &ts.title, &ts.display})
      imguiSize(font(st->weight), st->size);
  }
  ImGui::GetStyle().FontSizeBase = imguiSize(io.FontDefault, 14.0f);  // body { font-size: 14px }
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
  fontload::setLightText(ImGui::GetIO().Fonts, tokens().dark);
  const auto t0 = std::chrono::steady_clock::now();
  buildFonts();
  if (fontDebug())
    std::fprintf(stderr, "[fonts] initFonts %.1f ms\n",
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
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
  if (!g.initialized) return;
  if (g.dirty) {
    fontload::setLightText(ImGui::GetIO().Fonts, tokens().dark);
    buildFonts();
    return;
  }
  // Dark themes draw light text, which native smoothing renders heavier: re-bake
  // the glyphs in the other tone when the theme crosses over.
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  for (ImFont* f : atlas->Fonts) f->CurrentRasterizerDensity = density;  // see font()
  if (g.native && tokens().dark != fontload::lightText(atlas)) {
    fontload::setLightText(atlas, tokens().dark);
    for (auto& [w, lf] : g.byWeight)
      if (lf.font != nullptr) ImFontAtlasFontDiscardBakes(atlas, lf.font, 0);
  }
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
  ImFont* f = best->second.font;
  // ImGui keeps a font's bake density in the font, and updates it only for the
  // font PushFont makes current. Fonts drawn straight with AddText would bake
  // at density 1 and be stretched over a Retina framebuffer.
  f->CurrentRasterizerDensity = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  return f;
}

namespace {
float boxScaleOf(const ImFont* f) {
  auto it = g.boxScale.find(f);
  return it != g.boxScale.end() ? it->second : 1.0f;
}
}  // namespace

float imguiSize(ImFont* f, float cssPx) {
  const float box = boxScaleOf(f);
  return g.snapped.count(f) != 0 ? fontload::snapSize(f, cssPx, box) : cssPx * box;
}

void pushFont(float cssPx, int cssWeight) {
  ImFont* f = font(cssWeight);
  ImGui::PushFont(f, imguiSize(f, cssPx));
}

void popFont() { ImGui::PopFont(); }

float glyphBoxHeight(float cssPx, int cssWeight) { return cssPx * boxScaleOf(font(cssWeight)); }

ImVec2 textSize(std::string_view text, float cssPx, int cssWeight, float wrapWidth) {
  ImFont* f = font(cssWeight);
  const float size = imguiSize(f, cssPx);
  ImVec2 r = f->CalcTextSizeA(size, FLT_MAX, wrapWidth > 0 ? wrapWidth : 0.0f, text.data(), text.data() + text.size());
  r.y *= cssPx * boxScaleOf(f) / size;  // line count x the glyph box, not the (whole) ImGui size
  return r;
}

float addTextCrisp(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 col, std::string_view text) {
  if (f == nullptr || dl == nullptr) return 0.0f;
  ImFontBaked* baked = f->GetFontBaked(size);
  if (baked == nullptr) return 0.0f;
  const float scale = baked->Size > 0 ? size / baked->Size : 1.0f;
  const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  const ImDrawFlags savedFlags = dl->Flags;
  dl->Flags |= ImDrawFlags_TextNoPixelSnap;
  const char* b = text.data();
  const char* e = text.data() + text.size();
  float y = std::floor(pos.y * density) / density;
  float x = 0.0f, widest = 0.0f;
  while (b < e) {
    unsigned int c = 0;
    const int n = ImTextCharFromUtf8(&c, b, e);
    b += n > 0 ? n : 1;
    if (c == 0) break;
    if (c == '\n') {
      widest = std::max(widest, x);
      x = 0.0f;
      y += std::floor(size * density + 0.5f) / density;
      continue;
    }
    if (c == '\r') continue;
    f->RenderChar(dl, baked->Size, ImVec2(std::floor((pos.x + x) * density + 0.5f) / density, y), col, static_cast<ImWchar>(c));
    x += baked->GetCharAdvance(static_cast<ImWchar>(c)) * scale;
  }
  dl->Flags = savedFlags;
  return std::max(widest, x);
}

}  // namespace shiba::ui
