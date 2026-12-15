#include "app_icons.hpp"

#include <imgui_internal.h>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "shiba/core/main_queue.hpp"
#include "shiba/platform/app_icons.hpp"
#include "shiba/ui/memory_trim.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"
#include "stats_data.hpp"

namespace shiba::ui::stats {
namespace {

// ---- categoryIcons.tsx ------------------------------------------------------------------

const std::map<std::string, IconId>& categoryIcons() {
  static const std::map<std::string, IconId> m = {
      {"Developer Tools", IconId::Code},     {"Web Browser", IconId::Globe},
      {"Communication", IconId::Chat},       {"Social Networking", IconId::Chat},
      {"Design", IconId::Palette},           {"Graphics & Design", IconId::Palette},
      {"Productivity", IconId::Checklist},   {"Business", IconId::Checklist},
      {"Entertainment", IconId::Play},       {"Music", IconId::Play},
      {"Games", IconId::Play},               {"Utilities", IconId::Wrench},
  };
  return m;
}

// ---- appIconCache.ts ------------------------------------------------------------------------
// Resolved icons are cached forever; failures (null) are cached only briefly so
// a missing icon is retried later — e.g. once the app has run again / its icon
// becomes extractable — instead of staying blank for the whole session.

constexpr double kNullRetryMs = 60 * 1000;

struct CacheEntry {
  std::shared_ptr<Texture> tex;
  double at = 0;  // ms, steady clock
  bool pending = false;
};
std::unordered_map<std::string, CacheEntry> g_cache;

double nowMs() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Icon extraction gets its own thread so icons never queue behind a stats pass.
struct IconWorker {
  std::mutex mutex;
  std::condition_variable cv;
  std::deque<std::function<void()>> jobs;
};

void runIconJob(std::function<void()> job) {
  if (syncMode()) {
    job();
    return;
  }
  static IconWorker* w = [] {
    auto* created = new IconWorker();  // leaked: lives as long as the detached thread
    std::thread([created] {
      for (;;) {
        std::function<void()> next;
        {
          std::unique_lock lock(created->mutex);
          created->cv.wait(lock, [&] { return !created->jobs.empty(); });
          next = std::move(created->jobs.front());
          created->jobs.pop_front();
        }
        next();
      }
    }).detach();
    return created;
  }();
  {
    std::lock_guard lock(w->mutex);
    w->jobs.push_back(std::move(job));
  }
  w->cv.notify_one();
}

void store(const std::string& path, const std::vector<std::uint8_t>* png) {
  static const bool trimmed = (onMemoryTrim([] { std::erase_if(g_cache, [](const auto& kv) { return !kv.second.pending; }); }), true);
  (void)trimmed;
  CacheEntry& e = g_cache[path];
  e.pending = false;
  e.at = nowMs();
  e.tex = png && !png->empty() ? Texture::fromMemory(png->data(), png->size()) : nullptr;
}

}  // namespace

IconId categoryIcon(const std::string& category) {
  const auto it = categoryIcons().find(category);
  return it != categoryIcons().end() ? it->second : IconId::Tag;
}

std::shared_ptr<Texture> appIconTexture(const Opt<std::string>& path) {
  if (!path || path->empty()) return nullptr;
  auto it = g_cache.find(*path);
  if (it != g_cache.end()) {
    const CacheEntry& e = it->second;
    if (e.pending || e.tex || nowMs() - e.at <= kNullRetryMs) return e.tex;
  }
  CacheEntry& e = g_cache[*path];
  e.pending = true;
  const std::string p = *path;
  runIconJob([p] {
    auto png = platform::appIconPng(p);
    if (syncMode()) {
      store(p, png ? &*png : nullptr);
      return;
    }
    auto shared = std::make_shared<std::optional<std::vector<std::uint8_t>>>(std::move(png));
    core::MainQueue::instance().post([p, shared] {
      store(p, *shared ? &**shared : nullptr);
      requestRedraw();
    });
  });
  return g_cache[*path].tex;
}

void drawAppIcon(ImDrawList* dl, ImVec2 pos, const Opt<std::string>& path, const Opt<std::string>& category, float size) {
  const ImVec2 max(pos.x + size, pos.y + size);
  if (auto tex = appIconTexture(path)) {
    drawImage(dl, *tex, pos, max, ImageFit::Contain, 4.0f);
    return;
  }
  // The real app icon isn't always resolvable (background/helper processes,
  // apps without a Launch Services entry...) — fall back to the same icon
  // used for that app's category in the filter pills.
  const Tokens& t = tokens();
  dl->AddRectFilled(pos, max, t.surfaceSunken, 4.0f);
  const float inner = std::round(size * 0.65f);
  drawIcon(dl, categoryIcon(category ? *category : "Uncategorized"),
           ImVec2(pos.x + (size - inner) * 0.5f, pos.y + (size - inner) * 0.5f), inner, t.textTertiary);
}

void appIcon(const Opt<std::string>& path, const Opt<std::string>& category, float size) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size, window->DC.CursorPos.y + size));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, 0)) return;
  drawAppIcon(window->DrawList, bb.Min, path, category, size);
}

}  // namespace shiba::ui::stats
