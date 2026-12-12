// The tray on SDL_Tray (Windows, Linux). macOS has its own in mac/tray_mac.mm.
#include "tray.hpp"

#if !defined(__APPLE__) || defined(SHIBA_TRAY_SDL)

#include <SDL3/SDL.h>

#include <deque>
#include <vector>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/quick_timers.hpp"

namespace core = shiba::core;
namespace quick = shiba::ui::quick;

namespace {
constexpr size_t kRecent = 5;
}

struct AppTray::Impl {
  SDL_Tray* tray = nullptr;
  SDL_TrayMenu* menu = nullptr;
  std::function<void()> onOpen, onQuit;
  std::vector<core::EventBus::SubscriptionId> subscriptions;
  bool rebuildQueued = false;

  struct Action {
    Impl* self;
    std::function<void()> run;
  };
  std::deque<Action> actions;  // stable addresses for SDL's callbacks

  static void invoke(void* userdata, SDL_TrayEntry*) {
    // Copied, and run after SDL is done with the click: it can rebuild the menu.
    auto run = static_cast<Action*>(userdata)->run;
    core::MainQueue::instance().post(std::move(run));
  }

  SDL_TrayEntry* add(SDL_TrayMenu* to, const std::string& label, std::function<void()> run) {
    SDL_TrayEntry* e = SDL_InsertTrayEntryAt(to, -1, label.c_str(), SDL_TRAYENTRY_BUTTON);
    if (e != nullptr && run) {
      actions.push_back(Action{this, std::move(run)});
      SDL_SetTrayEntryCallback(e, &Impl::invoke, &actions.back());
    }
    return e;
  }

  void addHeader(const char* text) {
    if (SDL_TrayEntry* e = SDL_InsertTrayEntryAt(menu, -1, text, SDL_TRAYENTRY_BUTTON | SDL_TRAYENTRY_DISABLED)) (void)e;
  }

  void addTimer(const quick::Item& item) {
    // Labels are static: a running timer says so instead of showing a clock
    // that would be wrong a second later.
    const std::string state = item.running ? "running" : quick::clockText(item);
    SDL_TrayEntry* entry =
        SDL_InsertTrayEntryAt(menu, -1, (item.name + "  (" + state + ")").c_str(), SDL_TRAYENTRY_SUBMENU);
    if (entry == nullptr) return;
    SDL_TrayMenu* sub = SDL_CreateTraySubmenu(entry);
    const std::string key = item.key;
    add(sub, item.running ? "Pause" : "Start", [key] { quick::togglePlay(key); });
    add(sub, item.pinned ? "Unpin" : "Pin", [key, pinned = item.pinned] { quick::setPinned(key, !pinned); });
    add(sub, "Open", [item] { quick::openInApp(item); });
  }

  void rebuild() {
    if (tray == nullptr) return;
    int count = 0;
    while (const SDL_TrayEntry* const* entries = SDL_GetTrayEntries(menu, &count)) {
      if (count == 0) break;
      SDL_RemoveTrayEntry(const_cast<SDL_TrayEntry*>(entries[0]));
    }
    actions.clear();
    const quick::Groups g = quick::groups(core::nowMs(), kRecent);
    if (!g.active.empty()) {
      addHeader("Active");
      for (const auto& i : g.active) addTimer(i);
    }
    if (!g.recent.empty()) {
      addHeader("Recent");
      for (const auto& i : g.recent) addTimer(i);
    }
    if (!g.active.empty() || !g.recent.empty()) SDL_InsertTrayEntryAt(menu, -1, nullptr, SDL_TRAYENTRY_BUTTON);
    add(menu, "Open Shiba Track", onOpen);
    add(menu, "Quit", onQuit);
  }
};

AppTray::AppTray() = default;
AppTray::~AppTray() { destroy(); }

bool AppTray::create(const std::string& iconPath, std::function<void()> onOpen, std::function<void()> onQuit, bool visible) {
  if (impl_) return true;
  if (!visible) return false;
  impl_ = std::make_unique<Impl>();
  impl_->onOpen = std::move(onOpen);
  impl_->onQuit = std::move(onQuit);
  SDL_Surface* icon = SDL_LoadPNG(iconPath.c_str());
  if (icon == nullptr) SDL_Log("[tray] icon %s: %s", iconPath.c_str(), SDL_GetError());
  impl_->tray = SDL_CreateTray(icon, "Shiba Track");
  if (icon) SDL_DestroySurface(icon);
  if (impl_->tray == nullptr) {
    SDL_Log("[tray] SDL_CreateTray failed: %s", SDL_GetError());
    impl_.reset();
    return false;
  }
  impl_->menu = SDL_CreateTrayMenu(impl_->tray);
  impl_->rebuild();
  Impl* self = impl_.get();
  for (const char* topic : {core::topics::kTimersChanged, core::topics::kClockChanged, core::topics::kOverlayPinsChanged,
                            core::topics::kIdentityChanged})
    self->subscriptions.push_back(core::EventBus::instance().subscribe(topic, [self](const nlohmann::json&) {
      core::MainQueue::instance().post([self] {
        if (self->rebuildQueued) return;
        self->rebuildQueued = true;
        core::MainQueue::instance().post([self] {  // once per burst of events
          self->rebuildQueued = false;
          self->rebuild();
        });
      });
    }));
  return true;
}

void AppTray::destroy() {
  if (!impl_) return;
  for (auto id : impl_->subscriptions) core::EventBus::instance().unsubscribe(id);
  if (impl_->tray != nullptr) SDL_DestroyTray(impl_->tray);
  impl_->tray = nullptr;
  // Posted rebuilds may still hold the pointer: they run before the loop ends,
  // and destroy() is called after it.
  impl_.reset();
}

void* AppTray::openMenuForTest() { return nullptr; }

#endif
