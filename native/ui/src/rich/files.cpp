#include "files.hpp"

#include <SDL3/SDL.h>
#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>

#include "shiba/core/ids.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/memory_trim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "worker.hpp"

namespace fs = std::filesystem;

namespace shiba::ui::rich {
namespace {

Worker& imageWorker() {
  static Worker w;
  return w;
}

struct ImageEntry {
  std::shared_ptr<Texture> texture;
  bool pending = false;
  bool missing = false;
};
std::map<std::string, ImageEntry> g_images;  // UI thread only
std::atomic<int> g_generation{0};

bool isInside(const fs::path& child, const fs::path& parent) {
  if (parent.empty()) return false;
  std::error_code ec;
  const fs::path c = fs::weakly_canonical(child, ec);
  if (ec) return false;
  const fs::path p = fs::weakly_canonical(parent, ec);
  if (ec) return false;
  auto ci = c.begin();
  for (auto pi = p.begin(); pi != p.end(); ++pi, ++ci) {
    if (pi->empty()) continue;  // trailing separator
    if (ci == c.end() || *ci != *pi) return false;
  }
  return true;
}

fs::path userDataRoot() { return fs::path(app().userDataDir); }
fs::path imagesDir() { return app().stores ? app().stores->imagesDir() : fs::path(); }
fs::path attachmentsDir() { return app().stores ? app().stores->attachmentsDir() : fs::path(); }

std::string safeExt(const std::string& path, const char* fallback) {
  std::string ext = fs::path(path).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  // /^\.[a-z0-9]+$/
  bool ok = ext.size() >= 2 && ext[0] == '.';
  for (size_t i = 1; ok && i < ext.size(); ++i) ok = std::isalnum(static_cast<unsigned char>(ext[i])) != 0;
  return ok ? ext : std::string(fallback);
}

std::optional<std::string> copyInto(const fs::path& dir, const std::string& source, const char* fallbackExt) {
  if (dir.empty() || source.empty()) return std::nullopt;
  std::error_code ec;
  fs::create_directories(dir, ec);
  const fs::path dest = dir / (core::newId() + safeExt(source, fallbackExt));
  fs::copy_file(source, dest, fs::copy_options::overwrite_existing, ec);
  if (ec) return std::nullopt;
  return dest.string();
}

void deleteInside(const fs::path& dir, const std::string& stored) {
  const std::string p = resolveStoredPath(stored);
  if (p.empty() || !isInside(p, dir)) return;
  std::error_code ec;
  fs::remove(p, ec);
}

struct Decoded {
  int w = 0, h = 0;
  std::vector<unsigned char> rgba;
};

Decoded decodeFile(const std::string& path) {
  Decoded d;
  int n = 0;
  unsigned char* px = stbi_load(path.c_str(), &d.w, &d.h, &n, 4);
  if (px == nullptr) return {};
  // Downscale big photos by an integer box filter so textures stay <= 2048 px.
  int f = 1;
  while (d.w / f > 2048 || d.h / f > 2048) ++f;
  if (f == 1) {
    d.rgba.assign(px, px + static_cast<size_t>(d.w) * d.h * 4);
  } else {
    const int nw = d.w / f, nh = d.h / f;
    d.rgba.resize(static_cast<size_t>(nw) * nh * 4);
    for (int y = 0; y < nh; ++y)
      for (int x = 0; x < nw; ++x)
        for (int c = 0; c < 4; ++c) {
          unsigned sum = 0;
          for (int yy = 0; yy < f; ++yy)
            for (int xx = 0; xx < f; ++xx) sum += px[((static_cast<size_t>(y) * f + yy) * d.w + (x * f + xx)) * 4 + c];
          d.rgba[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<unsigned char>(sum / (f * f));
        }
    d.w = nw;
    d.h = nh;
  }
  stbi_image_free(px);
  return d;
}

std::string percentEncodePath(const std::string& p) {
  static const char* hexd = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : p) {
    if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hexd[c >> 4];
      out += hexd[c & 15];
    }
  }
  return out;
}

}  // namespace

bool screenshotMode() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_SCREENSHOT");
    return v != nullptr && *v != 0;
  }();
  return on;
}

std::string resolveStoredPath(const std::string& stored) {
  if (stored.empty()) return {};
  const fs::path root = userDataRoot();
  if (root.empty()) return {};
  std::error_code ec;
  const fs::path p(stored);
  if (p.is_absolute() && isInside(p, root)) return fs::exists(p, ec) ? p.string() : std::string();
  // Rebase by file name onto this identity's own folders (names are UUIDs).
  const fs::path name = p.filename();
  if (name.empty()) return {};
  for (const fs::path& dir : {imagesDir(), attachmentsDir()}) {
    if (dir.empty()) continue;
    const fs::path candidate = dir / name;
    if (isInside(candidate, root) && fs::exists(candidate, ec)) return candidate.string();
  }
  return {};
}

std::shared_ptr<Texture> imageTexture(const std::string& storedPath) {
  if (storedPath.empty()) return nullptr;
  static const bool trimmed = (onMemoryTrim([] { std::erase_if(g_images, [](const auto& kv) { return !kv.second.pending; }); }), true);
  (void)trimmed;
  ImageEntry& e = g_images[storedPath];
  if (e.texture || e.pending || e.missing) return e.texture;
  const std::string path = resolveStoredPath(storedPath);
  if (path.empty()) {
    e.missing = true;
    return nullptr;
  }
  if (screenshotMode()) {
    Decoded d = decodeFile(path);
    if (d.rgba.empty()) e.missing = true;
    else e.texture = Texture::fromRGBA(d.w, d.h, d.rgba.data());
    ++g_generation;
    return e.texture;
  }
  e.pending = true;
  imageWorker().post([storedPath, path] {
    auto d = std::make_shared<Decoded>(decodeFile(path));
    core::MainQueue::instance().post([storedPath, d] {
      ImageEntry& entry = g_images[storedPath];
      entry.pending = false;
      if (d->rgba.empty()) entry.missing = true;
      else entry.texture = Texture::fromRGBA(d->w, d->h, d->rgba.data());
      ++g_generation;
      requestRedraw();
    });
  });
  return nullptr;
}

bool imageMissing(const std::string& storedPath) {
  auto it = g_images.find(storedPath);
  return it != g_images.end() && it->second.missing;
}

int imageGeneration() { return g_generation.load(); }

std::optional<std::string> saveImageFrom(const std::string& sourcePath) { return copyInto(imagesDir(), sourcePath, ".png"); }
std::optional<std::string> copyImage(const std::string& storedPath) {
  const std::string src = resolveStoredPath(storedPath);
  if (src.empty()) return std::nullopt;
  return copyInto(imagesDir(), src, ".png");
}
std::optional<std::string> saveAttachmentFrom(const std::string& sourcePath) {
  return copyInto(attachmentsDir(), sourcePath, "");
}
std::optional<std::string> copyAttachment(const std::string& storedPath) {
  const std::string src = resolveStoredPath(storedPath);
  if (src.empty()) return std::nullopt;
  return copyInto(attachmentsDir(), src, "");
}

void deleteImageIfExists(const std::string& storedPath) {
  deleteInside(imagesDir(), storedPath);
  g_images.erase(storedPath);
}
void deleteAttachmentIfExists(const std::string& storedPath) { deleteInside(attachmentsDir(), storedPath); }

void openExternally(const std::string& storedPath) {
  if (screenshotMode()) return;
  const std::string p = resolveStoredPath(storedPath);
  if (p.empty()) return;
  SDL_OpenURL(("file://" + percentEncodePath(p)).c_str());
}

void openUrl(const std::string& url) {
  if (screenshotMode()) return;
  if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 || url.rfind("mailto:", 0) == 0)
    SDL_OpenURL(url.c_str());
}

void showOpenFileDialog(const std::vector<FileFilter>& filters, bool allowMany,
                        std::function<void(std::vector<std::string>)> onPicked) {
  if (screenshotMode()) return;
  struct Ctx {
    std::vector<std::string> names, patterns;
    std::vector<SDL_DialogFileFilter> sdl;
    std::function<void(std::vector<std::string>)> cb;
  };
  auto* ctx = new Ctx;
  ctx->cb = std::move(onPicked);
  for (const auto& f : filters) {
    ctx->names.push_back(f.name);
    ctx->patterns.push_back(f.pattern);
  }
  for (size_t i = 0; i < filters.size(); ++i)
    ctx->sdl.push_back(SDL_DialogFileFilter{ctx->names[i].c_str(), ctx->patterns[i].c_str()});
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* list, int) {
        auto* c = static_cast<Ctx*>(userdata);
        std::vector<std::string> picked;
        if (list != nullptr)
          for (const char* const* p = list; *p != nullptr; ++p) picked.emplace_back(*p);
        // The callback may run on another thread: hop to the UI thread.
        core::MainQueue::instance().post([c, picked = std::move(picked)] {
          if (c->cb) c->cb(picked);
          delete c;
          requestRedraw();
        });
      },
      ctx, nullptr, ctx->sdl.empty() ? nullptr : ctx->sdl.data(), static_cast<int>(ctx->sdl.size()), nullptr, allowMany);
}

const std::vector<FileFilter>& imageFilters() {
  static const std::vector<FileFilter> f = {{"Images", "png;jpg;jpeg;gif;bmp;webp;tga"}};
  return f;
}
const std::vector<FileFilter>& pdfFilters() {
  static const std::vector<FileFilter> f = {{"PDF", "pdf"}};
  return f;
}
const std::vector<FileFilter>& audioFilters() {
  static const std::vector<FileFilter> f = {{"Audio", "mp3;wav;flac;ogg;m4a;aac"}};
  return f;
}

FileKind kindForPath(const std::string& path) {
  std::string ext = fs::path(path).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  for (const char* e : {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp", ".tga", ".svg", ".heic"})
    if (ext == e) return FileKind::Image;
  for (const char* e : {".mp3", ".wav", ".flac", ".ogg", ".m4a", ".aac", ".opus"})
    if (ext == e) return FileKind::Audio;
  if (ext == ".pdf") return FileKind::Pdf;
  return FileKind::Other;
}

std::string fileName(const std::string& path) { return fs::path(path).filename().string(); }

}  // namespace shiba::ui::rich
