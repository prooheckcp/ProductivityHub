#include "screens/timers/timer_images.hpp"

#include <SDL3/SDL_dialog.h>
#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>
#include <unordered_map>
#include <vector>

#include "shiba/core/ids.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/memory_trim.hpp"

namespace fs = std::filesystem;

namespace shiba::ui::timers {
namespace {

// Cards draw at most 220 CSS px (the run modal); keep >= 2x that for Retina.
constexpr int kMinShortSide = 480;

fs::path userDataRoot() {
  const std::string& dir = app().userDataDir;
  if (dir.empty()) return {};
  std::error_code ec;
  fs::path p = fs::weakly_canonical(fs::path(dir), ec);
  if (ec) p = fs::path(dir);
  return p.lexically_normal();
}

bool isInside(const fs::path& p, const fs::path& root) {
  if (root.empty()) return false;
  const fs::path rel = p.lexically_normal().lexically_relative(root);
  if (rel.empty()) return false;
  const std::string first = rel.begin()->string();
  return first != ".." && first != ".";
}

// Where a stored path's file lives inside <userData>, or empty.
fs::path resolveInside(const std::string& stored) {
  const fs::path root = userDataRoot();
  if (root.empty() || stored.empty()) return {};
  const fs::path p = fs::path(stored).lexically_normal();
  if (p.is_absolute() && isInside(p, root)) return p;
  // Rebase on the part after the app folder ("productivityhub/accounts/<id>/images/x.png").
  std::vector<fs::path> parts(p.begin(), p.end());
  for (size_t i = parts.size(); i-- > 0;) {
    if (parts[i] == core::kAppFolderName) {
      fs::path rebased = root;
      for (size_t j = i + 1; j < parts.size(); ++j) rebased /= parts[j];
      if (isInside(rebased, root)) {
        std::error_code ec;
        if (fs::exists(rebased, ec)) return rebased;
      }
      break;
    }
  }
  if (app().stores) {
    const fs::path byName = app().stores->imagesDir() / p.filename();
    std::error_code ec;
    if (isInside(byName, root) && fs::exists(byName, ec)) return byName;
  }
  return {};
}

std::shared_ptr<Texture> decode(const fs::path& path) {
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load(path.string().c_str(), &w, &h, &n, 4);
  if (px == nullptr) return nullptr;
  // Box-filter big photos down: the GPU samples without mipmaps, so a 4000px
  // photo shown at 240px would shimmer.
  const int factor = std::max(1, std::min(w, h) / kMinShortSide);
  std::shared_ptr<Texture> tex;
  if (factor <= 1) {
    tex = Texture::fromRGBA(w, h, px);
  } else {
    const int ow = w / factor, oh = h / factor;
    std::vector<unsigned char> out(static_cast<size_t>(ow) * oh * 4);
    const int area = factor * factor;
    for (int y = 0; y < oh; ++y) {
      for (int x = 0; x < ow; ++x) {
        unsigned int acc[4] = {0, 0, 0, 0};
        for (int dy = 0; dy < factor; ++dy) {
          const unsigned char* row = px + (static_cast<size_t>(y * factor + dy) * w + static_cast<size_t>(x) * factor) * 4;
          for (int dx = 0; dx < factor; ++dx)
            for (int c = 0; c < 4; ++c) acc[c] += row[dx * 4 + c];
        }
        unsigned char* o = out.data() + (static_cast<size_t>(y) * ow + x) * 4;
        for (int c = 0; c < 4; ++c) o[c] = static_cast<unsigned char>(acc[c] / area);
      }
    }
    tex = Texture::fromRGBA(ow, oh, out.data());
  }
  stbi_image_free(px);
  return tex;
}

struct CacheEntry {
  std::shared_ptr<Texture> tex;  // null: missing or undecodable (not retried)
};
std::unordered_map<std::string, CacheEntry>& cache() {
  static std::unordered_map<std::string, CacheEntry> c;
  static const bool trimmed = (onMemoryTrim([] { c.clear(); }), true);
  (void)trimmed;
  return c;
}

}  // namespace

std::string storedImageFile(const std::string& storedPath) { return resolveInside(storedPath).string(); }

std::shared_ptr<Texture> userImage(const std::string& storedPath) {
  if (storedPath.empty()) return nullptr;
  auto& c = cache();
  auto it = c.find(storedPath);
  if (it != c.end()) return it->second.tex;
  CacheEntry e;
  const fs::path p = resolveInside(storedPath);
  if (!p.empty()) e.tex = decode(p);
  c.emplace(storedPath, e);
  return e.tex;
}

std::shared_ptr<Texture> timerCover(const Opt<std::string>& imagePath) {
  if (imagePath) {
    if (auto tex = userImage(*imagePath)) return tex;
  }
  return image(ImageId::ShibaClock);
}

std::optional<std::string> saveImageFrom(const std::string& sourcePath) {
  if (!app().stores) return std::nullopt;
  const fs::path dir = app().stores->imagesDir();
  if (!isInside(dir, userDataRoot())) return std::nullopt;
  std::error_code ec;
  fs::create_directories(dir, ec);
  std::string ext = fs::path(sourcePath).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return std::tolower(ch); });
  bool safe = ext.size() > 1 && ext[0] == '.';
  for (size_t i = 1; safe && i < ext.size(); ++i) safe = std::isalnum(static_cast<unsigned char>(ext[i])) != 0;
  const fs::path dest = dir / (core::newId() + (safe ? ext : std::string(".png")));
  fs::copy_file(sourcePath, dest, fs::copy_options::overwrite_existing, ec);
  if (ec) return std::nullopt;
  return dest.string();
}

void deleteImageIfExists(const Opt<std::string>& path) {
  if (!path || path->empty()) return;
  const fs::path p = fs::path(*path).lexically_normal();
  if (!p.is_absolute() || !isInside(p, userDataRoot())) return;
  std::error_code ec;
  if (fs::exists(p, ec)) fs::remove(p, ec);
  cache().erase(*path);
}

namespace {

struct PickRequest {
  std::function<void(const std::string&)> onPicked;
};

void SDLCALL onDialogResult(void* userdata, const char* const* filelist, int /*filter*/) {
  auto* req = static_cast<PickRequest*>(userdata);
  std::string chosen = (filelist && filelist[0]) ? std::string(filelist[0]) : std::string();
  // The callback may run on another thread: hop to the UI thread.
  core::MainQueue::instance().post([req, chosen]() {
    if (!chosen.empty() && req->onPicked) req->onPicked(chosen);
    delete req;
  });
}

}  // namespace

void pickImageFile(std::function<void(const std::string&)> onPicked) {
  static const SDL_DialogFileFilter kFilters[] = {{"Images", "png;jpg;jpeg;gif;bmp"}};
  auto* req = new PickRequest{std::move(onPicked)};
  SDL_ShowOpenFileDialog(onDialogResult, req, nullptr, kFilters, 1, nullptr, false);
}

}  // namespace shiba::ui::timers
