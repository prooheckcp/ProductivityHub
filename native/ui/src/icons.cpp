#include "shiba/ui/icons.hpp"
#include "shiba/ui/memory_trim.hpp"

#include <imgui_internal.h>
#include <nanosvg.h>
#include <nanosvgrast.h>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace shiba::ui {
namespace {

struct IconSource {
  const char* name;
  const char* svg;
};

constexpr IconSource kIconSources[] = {
#include "icons_data.inc"
};
static_assert(std::size(kIconSources) == static_cast<size_t>(IconId::Count), "icons_data.inc out of sync with IconId");

std::string g_assetsDir;
std::vector<ImTextureData*> g_dying;     // released, waiting for the backend to destroy them
std::vector<ImTextureData*> g_uploading; // CPU copy still held until the backend uploads it

struct IconKey {
  int id;
  int px;
  ImU32 color;  // only for icons with fixed colours; 0 for tintable ones
  bool operator<(const IconKey& o) const { return std::tie(id, px, color) < std::tie(o.id, o.px, o.color); }
};
std::map<IconKey, std::shared_ptr<Texture>> g_iconCache;
std::array<bool, static_cast<size_t>(IconId::Count)> g_fixedColor{};
std::map<ImageId, std::shared_ptr<Texture>> g_images;
std::unordered_map<std::string, std::shared_ptr<Texture>> g_langIcons;

std::string cssColor(ImU32 c) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "#%02x%02x%02x", (c >> IM_COL32_R_SHIFT) & 0xFF, (c >> IM_COL32_G_SHIFT) & 0xFF,
                (c >> IM_COL32_B_SHIFT) & 0xFF);
  return buf;
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
  for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
  return s;
}

std::shared_ptr<Texture> rasterize(IconId id, int px, ImU32 color) {
  const IconSource& src = kIconSources[static_cast<size_t>(id)];
  // Tintable icons are rasterised white and coloured by the vertex colour; the
  // rest bake the colour in.
  std::string svg = replaceAll(src.svg, "currentColor", color == 0 ? "#ffffff" : cssColor(color));
  NSVGimage* img = nsvgParse(svg.data(), "px", 96.0f);
  if (img == nullptr) return nullptr;
  std::vector<unsigned char> pixels(static_cast<size_t>(px) * px * 4, 0);
  NSVGrasterizer* rast = nsvgCreateRasterizer();
  const float scale = static_cast<float>(px) / std::max(1.0f, img->width);
  nsvgRasterize(rast, img, 0, 0, scale, pixels.data(), px, px, px * 4);
  nsvgDeleteRasterizer(rast);
  nsvgDelete(img);
  return Texture::fromRGBA(px, px, pixels.data());
}

const Texture* iconTexture(IconId id, float size, ImU32 color) {
  const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  const int px = std::max(1, static_cast<int>(std::lround(size * density)));
  const bool fixed = g_fixedColor[static_cast<size_t>(id)];
  const IconKey key{static_cast<int>(id), px, fixed ? (color | IM_COL32_A_MASK) : 0u};
  auto it = g_iconCache.find(key);
  if (it == g_iconCache.end()) it = g_iconCache.emplace(key, rasterize(id, px, key.color)).first;
  return it->second.get();
}

const char* imageFile(ImageId id) {
  switch (id) {
    case ImageId::Logo: return "logo.png";
    case ImageId::LogoText: return "logo-text.png";
    case ImageId::Doge: return "doge.png";
    case ImageId::ShibaArtist: return "shiba-artist.png";
    case ImageId::ShibaClock: return "shiba-clock.png";
    case ImageId::VscodeExtensionIcon: return "vscode-extension-icon.png";
    case ImageId::Avatar1: return "avatars/profile-1.png";
    case ImageId::Avatar2: return "avatars/profile-2.png";
    case ImageId::Avatar3: return "avatars/profile-3.png";
    case ImageId::Avatar4: return "avatars/profile-4.png";
    case ImageId::Avatar5: return "avatars/profile-5.png";
    case ImageId::Avatar6: return "avatars/profile-6.png";
  }
  return "";
}

}  // namespace

// ---- Texture ----------------------------------------------------------------------------

Texture::~Texture() {
  if (data_ == nullptr) return;
  if (ImGui::GetCurrentContext() == nullptr) {
    delete data_;
    return;
  }
  data_->WantDestroyNextFrame = true;
  g_dying.push_back(data_);
}

std::shared_ptr<Texture> Texture::fromRGBA(int width, int height, const unsigned char* rgba) {
  if (width <= 0 || height <= 0 || rgba == nullptr || ImGui::GetCurrentContext() == nullptr) return nullptr;
  auto* tex = new ImTextureData();
  tex->Create(ImTextureFormat_RGBA32, width, height);
  std::memcpy(tex->Pixels, rgba, static_cast<size_t>(width) * height * 4);
  tex->UseColors = true;
  tex->UsedRect = ImTextureRect{0, 0, static_cast<unsigned short>(width), static_cast<unsigned short>(height)};
  ImGui::RegisterUserTexture(tex);
  g_uploading.push_back(tex);
  std::shared_ptr<Texture> out(new Texture());
  out->data_ = tex;
  out->width_ = width;
  out->height_ = height;
  return out;
}

std::shared_ptr<Texture> Texture::fromFile(const std::string& path) {
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (px == nullptr) return nullptr;
  auto tex = fromRGBA(w, h, px);
  stbi_image_free(px);
  return tex;
}

std::shared_ptr<Texture> Texture::fromMemory(const unsigned char* data, size_t size) {
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &n, 4);
  if (px == nullptr) return nullptr;
  auto tex = fromRGBA(w, h, px);
  stbi_image_free(px);
  return tex;
}

ImTextureRef Texture::ref() const { return data_->GetTexRef(); }

// ---- Icons ---------------------------------------------------------------------------------

void drawIcon(ImDrawList* dl, IconId id, ImVec2 pos, float size, ImU32 color) {
  const Texture* tex = iconTexture(id, size, color);
  if (tex == nullptr) return;
  // Snap to device pixels so 1:1 rasterised strokes stay crisp.
  const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  pos.x = std::round(pos.x * density) / density;
  pos.y = std::round(pos.y * density) / density;
  const bool fixed = g_fixedColor[static_cast<size_t>(id)];
  const ImU32 tint = fixed ? IM_COL32(255, 255, 255, (color >> IM_COL32_A_SHIFT) & 0xFF) : color;
  dl->AddImage(tex->ref(), pos, ImVec2(pos.x + size, pos.y + size), ImVec2(0, 0), ImVec2(1, 1), tint);
}

void icon(IconId id, float size, ImU32 color) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size, window->DC.CursorPos.y + size));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, 0)) return;
  drawIcon(window->DrawList, id, bb.Min, size, color);
}

// ---- Images ----------------------------------------------------------------------------------

std::shared_ptr<Texture> image(ImageId id) {
  auto it = g_images.find(id);
  if (it != g_images.end()) return it->second;
  auto tex = Texture::fromFile(g_assetsDir + "/images/" + imageFile(id));
  g_images[id] = tex;
  return tex;
}

std::shared_ptr<Texture> avatarTemplate(int index) {
  if (index < 0 || index > 5) index = 0;
  return image(static_cast<ImageId>(static_cast<int>(ImageId::Avatar1) + index));
}

std::shared_ptr<Texture> languageIcon(std::string_view language) {
  // Display language name (as stored on coding sessions) -> icon filename.
  static const std::map<std::string, std::string, std::less<>> kNameToFile = {
      {"C++", "c++"}, {"C", "c"}, {"C#", "csharp"}, {"Batch", "batch"}, {"CSS", "css"}, {"Dart", "dart"},
      {"Dockerfile", "docker"}, {"Go", "go"}, {"HTML", "html"}, {"INI", "ini"}, {"Java", "java"},
      {"JavaScript", "javascript"}, {"JSON", "json"}, {"Kotlin", "kotlin"}, {"Lua", "lua"}, {"Luau", "luau"},
      {"Markdown", "markdown"}, {"Objective-C", "objectivec"}, {"Perl", "perl"}, {"PHP", "php"},
      {"PowerShell", "powershell"}, {"Python", "python"}, {"Ruby", "ruby"}, {"Rust", "rust"}, {"Scala", "scala"},
      {"SCSS", "scss"}, {"Shell", "shell"}, {"SQL", "sql"}, {"TOML", "toml"}, {"TypeScript", "typescript"},
      {"YAML", "yaml"}};
  // Bundled files, lowercased name without extension -> real file name (INI.png).
  static const std::map<std::string, std::string> kFiles = [] {
    std::map<std::string, std::string> files;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(g_assetsDir + "/images/languages", ec)) {
      if (e.path().extension() != ".png") continue;
      std::string stem = e.path().stem().string();
      std::string lower = stem;
      std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      files[lower] = e.path().filename().string();
    }
    return files;
  }();
  std::string key;
  if (auto m = kNameToFile.find(language); m != kNameToFile.end() && kFiles.count(m->second)) {
    key = m->second;
  } else {
    key = std::string(language);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!kFiles.count(key)) return nullptr;
  }
  auto it = g_langIcons.find(key);
  if (it != g_langIcons.end()) return it->second;
  auto tex = Texture::fromFile(g_assetsDir + "/images/languages/" + kFiles.at(key));
  g_langIcons[key] = tex;
  return tex;
}

void drawImage(ImDrawList* dl, const Texture& tex, ImVec2 min, ImVec2 max, ImageFit fit, float rounding, ImU32 tint) {
  ImVec2 uv0(0, 0), uv1(1, 1);
  const ImVec2 ts = tex.size();
  const float bw = max.x - min.x, bh = max.y - min.y;
  if (ts.x <= 0 || ts.y <= 0 || bw <= 0 || bh <= 0) return;
  const float boxAspect = bw / bh, texAspect = ts.x / ts.y;
  if (fit == ImageFit::Cover) {
    // object-fit: cover crops the longer side, centred.
    if (texAspect > boxAspect) {
      const float u = boxAspect / texAspect;
      uv0.x = (1 - u) / 2;
      uv1.x = 1 - uv0.x;
    } else {
      const float v = texAspect / boxAspect;
      uv0.y = (1 - v) / 2;
      uv1.y = 1 - uv0.y;
    }
  } else if (fit == ImageFit::Contain) {
    if (texAspect > boxAspect) {
      const float h = bw / texAspect;
      min.y += (bh - h) / 2;
      max.y = min.y + h;
    } else {
      const float w = bh * texAspect;
      min.x += (bw - w) / 2;
      max.x = min.x + w;
    }
  }
  if (rounding > 0)
    dl->AddImageRounded(tex.ref(), min, max, uv0, uv1, tint, rounding);
  else
    dl->AddImage(tex.ref(), min, max, uv0, uv1, tint);
}

void initIcons(const std::string& dir) {
  g_assetsDir = dir;
  onMemoryTrim(shutdownIcons);
  for (size_t i = 0; i < std::size(kIconSources); ++i) {
    // Fixed colours of their own: any hex colour literal in the SVG.
    std::string_view svg = kIconSources[i].svg;
    g_fixedColor[i] = svg.find("=\"#") != std::string_view::npos;
  }
}

void collectTextures() {
  for (size_t i = 0; i < g_uploading.size();) {
    ImTextureData* t = g_uploading[i];
    if (t->Status == ImTextureStatus_OK) {
      t->DestroyPixels();  // the GPU has its copy
      g_uploading.erase(g_uploading.begin() + static_cast<long>(i));
    } else if (t->WantDestroyNextFrame) {
      g_uploading.erase(g_uploading.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
  for (size_t i = 0; i < g_dying.size();) {
    ImTextureData* t = g_dying[i];
    if (t->Status == ImTextureStatus_Destroyed) {
      ImGui::UnregisterUserTexture(t);
      delete t;
      g_dying.erase(g_dying.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
}

void shutdownIcons() {
  g_iconCache.clear();
  g_images.clear();
  g_langIcons.clear();
}

const std::string& assetsDir() { return g_assetsDir; }

}  // namespace shiba::ui
