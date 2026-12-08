// Shiba Track: windows, event loop, tray and background engine (port of
// src/main/index.ts, tray.ts, authProtocol.ts, loginItem.ts, overlayWindow.ts).
//
// The loop renders only when something changed (native/ARCHITECTURE.md section
// 4): it sleeps in SDL_WaitEvent / SDL_WaitEventTimeout until input arrives, a
// worker wakes it through EventBus / MainQueue, or a screen asked for a frame
// with ui::requestRedrawIn(). Hidden to the tray, the main window renders
// nothing at all.
//
// Closing the main window hides it (index.ts 'close' handler); the app keeps
// tracking in the background. Quit comes from the tray menu, Cmd+Q or a signal.
//
// Screenshot mode (SHIBA_SCREENSHOT=<out.png>) renders one route off-screen into
// a texture and writes it as a PNG, never touching the screen:
//   SHIBA_ROUTE   route to render (default "/")
//   SHIBA_THEME   gradient id (default "indigo")
//   SHIBA_LANG    en | ja | zh | pt | es (default: system)
//   SHIBA_FONT    system | serif | rounded | mono | comic | arial
//   SHIBA_SIDEBAR_COLLAPSED=1
//   SHIBA_DEBUG_STATE=upgrade-note   show the one-time upgrade note
// Overlay screenshot mode (SHIBA_OVERLAY_SCREENSHOT=<out.png>) renders the
// timer overlay off-screen the same way:
//   SHIBA_OVERLAY_HOVER=1      draw the cards hovered (full opacity)
//   SHIBA_OVERLAY_ACH=<id>     add an achievement popup (e.g. timers-1)
//   SHIBA_OVERLAY_BG=<rrggbb>  stand-in desktop colour behind it (default 5a6070)
// Neither screenshot mode starts the engine, tray or heartbeat server.
//
// Other environment: SHIBA_HEARTBEAT_PORT (default 51820, 0 = any free port),
// SHIBA_ALERTS_LOG_ONLY=1 (log notifications and alarm rings instead),
// SHIBA_LOOP_DEBUG=1 (log why each frame rendered), --hidden (start in the tray).
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "app_shell.hpp"
#include "engine.hpp"
#include "overlay_window.hpp"
#include "quit_signals.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/importer.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/platform/login_item.hpp"
#include "shiba/platform/notifications.hpp"
#include "shiba/platform/url_scheme.hpp"
#include "shiba/platform/app.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/overlay.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/services.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/ui.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/modal.hpp"
#include "tray.hpp"
#include "window_chrome.hpp"

// The accounts module's app-facing calls (ui/src/accounts/accounts_api.hpp, not
// yet a public header). Weak where the toolchain allows, so the app still links
// if that module is not built in.
#if defined(__clang__) || defined(__GNUC__)
#define SHIBA_WEAK __attribute__((weak))
#else
#define SHIBA_WEAK
#endif
namespace shiba::ui {
SHIBA_WEAK void initAccounts();
SHIBA_WEAK void accountsOnWindowHidden();
SHIBA_WEAK void accountsOnQuit();
SHIBA_WEAK void shutdownAccounts();
}  // namespace shiba::ui

namespace core = shiba::core;
namespace platform = shiba::platform;
namespace ui = shiba::ui;

namespace {

std::string env(const char* name) {
  const char* v = std::getenv(name);
  return v ? std::string(v) : std::string();
}

std::string findAssetsDir() {
  // Bundle: Contents/Resources/assets (SDL_GetBasePath is Contents/Resources/);
  // elsewhere assets/ next to the executable; then the source tree.
  if (const char* base = SDL_GetBasePath()) {
    const std::filesystem::path p = std::filesystem::path(base) / "assets";
    std::error_code ec;
    if (std::filesystem::is_directory(p / "locales", ec)) return p.string();
  }
  return SHIBA_ASSETS_DIR;
}

shiba::FontChoice parseFont(const std::string& s) {
  if (s == "serif") return shiba::FontChoice::Serif;
  if (s == "rounded") return shiba::FontChoice::Rounded;
  if (s == "mono") return shiba::FontChoice::Mono;
  if (s == "comic") return shiba::FontChoice::Comic;
  if (s == "arial") return shiba::FontChoice::Arial;
  return shiba::FontChoice::System;
}

Uint32 g_wakeEvent = 0;
std::atomic<bool> g_wakePending{false};

// From any thread: wake the loop once (pushes are coalesced until handled).
void wakeLoop() {
  if (g_wakePending.exchange(true)) return;
  SDL_Event ev{};
  ev.type = g_wakeEvent;
  SDL_PushEvent(&ev);
}

SDL_HitTestResult hitTest(SDL_Window*, const SDL_Point* area, void*) {
  return ui::isWindowDragPoint(static_cast<float>(area->x), static_cast<float>(area->y)) ? SDL_HITTEST_DRAGGABLE
                                                                                         : SDL_HITTEST_NORMAL;
}

// ---- Main window state (index.ts mainWindow) ------------------------------------------

SDL_Window* g_window = nullptr;
bool g_visible = false;
int g_pendingFrames = 0;
OverlayWindow* g_overlay = nullptr;

// showMainWindow(): show + focus.
void showMainWindow() {
  if (g_window == nullptr) return;
  const SDL_WindowFlags flags = SDL_GetWindowFlags(g_window);
  if (flags & SDL_WINDOW_HIDDEN) SDL_ShowWindow(g_window);
  if (flags & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(g_window);
  SDL_RaiseWindow(g_window);
  platform::activateApp();
  g_visible = true;
  g_pendingFrames = std::max(g_pendingFrames, 3);
  wakeLoop();
}

// authProtocol.ts handleDeepLinkUrl(): focus the window and hand the URL to
// whoever finishes the sign-in (the accounts module subscribes).
void handleDeepLink(const std::string& url) {
  if (!platform::isDeepLink(url)) return;
  showMainWindow();
  core::EventBus::instance().publish(core::topics::kAuthDeepLink, url);
}

// index.ts 'second-instance' (Windows/Linux; the URL arrives as an argument).
void onSecondInstance(const std::vector<std::string>& args) {
  if (auto url = platform::findDeepLink(args)) handleDeepLink(*url);
  else showMainWindow();
}

// ---- One-time upgrade note (plan Phase 7) ----------------------------------------------
// The Electron session (Chromium storage) and the Google Calendar tokens
// (Electron safeStorage) cannot be carried over. The first native launch of an
// identity whose data came from the Electron JSON files says so once; a marker
// file in the identity root records that it was shown.

struct UpgradeNote {
  bool open = false;
  bool account = false;
  std::filesystem::path marker;
};
UpgradeNote g_upgrade;
bool g_upgradeNoteAllowed = true;

void checkUpgradeNote(core::StoreContext* stores) {
  g_upgrade.open = false;
  if (stores == nullptr || !g_upgradeNoteAllowed) return;
  const std::filesystem::path root = stores->identityRoot();
  g_upgrade.marker = root / ".native-upgrade-note-shown";
  g_upgrade.account = stores->getAuthState().mode == shiba::AuthMode::Account;
  std::error_code ec;
  g_upgrade.open = core::hasLegacyJson(core::dataDirOf(root)) && !std::filesystem::exists(g_upgrade.marker, ec);
}

void drawUpgradeNote() {
  if (!g_upgrade.open) return;
  bool open = true;
  ui::ModalOptions opts;
  opts.width = 440.0f;
  opts.id = "native-upgrade-note";
  if (ui::beginModal("Welcome to the new Shiba Track", &open, opts)) {
    ui::TextStyle body;
    body.wrap = true;
    body.color = ui::tokens().textSecondary;
    ui::text("Your timers, tasks, notes and stats have been carried over to this version.", body);
    ui::gap(10);
    if (g_upgrade.account)
      ui::text("Two things could not come along: please sign in again, and if you use Google Calendar, reconnect it "
               "in Settings.",
               body);
    else
      ui::text("If you use Google Calendar, please reconnect it in Settings: the old connection could not come along.",
               body);
    if (ui::modalFooter()) {
      ui::ButtonOptions primary;
      primary.variant = ui::ButtonVariant::Primary;
      if (ui::button("Got it", primary)) open = false;
    }
    ui::endModal();
  }
  if (!open) {
    g_upgrade.open = false;
    std::ofstream(g_upgrade.marker) << "shown\n";
  }
}

// ---- Rendering ---------------------------------------------------------------------------

void renderFrame(SDL_Renderer* renderer, bool fixedStep) {
  core::MainQueue::instance().drain();
  ui::beginFrame();
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  // Screenshot frames advance 100ms each so entrance animations finish.
  if (fixedStep) {
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = 0.1f;
    // A hidden window reports display scale 1 on macOS while its backing store
    // is still high density; use the real pixel ratio for the off-screen target.
    int lw = 0, lh = 0, pw = 0, ph = 0;
    SDL_Window* window = SDL_GetRenderWindow(renderer);
    SDL_GetWindowSize(window, &lw, &lh);
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    if (lw > 0 && lh > 0) io.DisplayFramebufferScale = ImVec2(static_cast<float>(pw) / lw, static_cast<float>(ph) / lh);
  }
  ImGui::NewFrame();
  ui::drawFrame();
  drawUpgradeNote();
  ImGui::Render();
  // ImGui works in window points; the renderer draws in pixels (also sets the
  // off-screen target's own view scale in screenshot mode).
  const ImVec2 fbScale = ImGui::GetIO().DisplayFramebufferScale;
  SDL_SetRenderScale(renderer, fbScale.x, fbScale.y);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderClear(renderer);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
}

bool writeScreenshot(SDL_Renderer* renderer, const std::string& path) {
  SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
  if (shot == nullptr) {
    SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
    return false;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(shot);
  if (rgba == nullptr) return false;
  // Drop row padding before encoding.
  std::vector<unsigned char> pixels(static_cast<size_t>(rgba->w) * rgba->h * 4);
  for (int y = 0; y < rgba->h; ++y)
    std::copy_n(static_cast<unsigned char*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch, static_cast<size_t>(rgba->w) * 4,
                pixels.data() + static_cast<size_t>(y) * rgba->w * 4);
  for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;  // the window is opaque
  const bool ok = ui::writePng(path, rgba->w, rgba->h, pixels.data());
  SDL_DestroySurface(rgba);
  return ok;
}

int minTimeout(int a, int b) {
  if (a < 0) return b;
  if (b < 0) return a;
  return std::min(a, b);
}

}  // namespace

int main(int argc, char** argv) {
  watchQuitSignals();
  const std::string screenshotPath = env("SHIBA_SCREENSHOT");
  const std::string overlayShotPath = env("SHIBA_OVERLAY_SCREENSHOT");
  const bool screenshot = !screenshotPath.empty();
  const bool overlayShot = !overlayShotPath.empty();
  const bool offscreen = screenshot || overlayShot;
  g_upgradeNoteAllowed = !offscreen || env("SHIBA_DEBUG_STATE") == "upgrade-note";

  const std::vector<std::string> args(argv, argv + argc);
  if (!offscreen) {
    // index.ts requestSingleInstanceLock(): Windows/Linux forward this launch's
    // arguments (the OAuth deep link) to the running app and quit. macOS keeps
    // one instance itself and always gets the lock.
    const bool primary = platform::singleInstanceAcquire(args, [](const std::vector<std::string>& forwarded) {
      core::MainQueue::instance().post([forwarded] { onSecondInstance(forwarded); });
    });
    if (!primary) return 0;
    platform::beginLaunchObservation();  // before SDL_Init: sees the login-item launch event
  }

  // The hidden-to-tray app has no visible window, and the overlay is a window
  // too: closing the main window must never quit.
  SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  // loginItem.ts wasLaunchedHidden(): start in the tray.
  const bool launchedHidden = !offscreen && platform::wasLaunchedHidden(argc, argv);
  if (!offscreen) platform::registerUrlScheme();  // registerAuthProtocol(); no-op on macOS (Info.plist)

  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (offscreen || launchedHidden) flags |= SDL_WINDOW_HIDDEN;
  SDL_Window* window = SDL_CreateWindow("Shiba Track", 1200, 800, flags);
  if (window == nullptr) {
    SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
    return 1;
  }
  g_window = window;
  SDL_SetWindowMinimumSize(window, 860, 560);
  applyWindowChrome(window);
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  if (renderer == nullptr) {
    SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
    return 1;
  }
  if (!offscreen) SDL_SetRenderVSync(renderer, 1);
  SDL_SetWindowHitTest(window, hitTest, nullptr);

  g_wakeEvent = SDL_RegisterEvents(1);
  core::EventBus::instance().setWakeHook(wakeLoop);
  core::MainQueue::instance().setWakeHook(wakeLoop);

  IMGUI_CHECKVERSION();
  ImGuiContext* mainContext = ImGui::CreateContext();
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);

  ui::InitOptions opts;
  opts.assetsDir = findAssetsDir();
  // Until cutover the real data folder is only opened when explicitly allowed:
  // development runs must point SHIBA_USER_DATA_DIR at a scratch copy.
  std::unique_ptr<core::StoreContext> stores;
  bool realData = false;
  {
    std::filesystem::path dataDir;
    if (!env("SHIBA_USER_DATA_DIR").empty()) {
      dataDir = env("SHIBA_USER_DATA_DIR");
    } else if (env("SHIBA_ALLOW_REAL_DATA") == "1") {
      if (auto p = core::resolveUserDataDir()) dataDir = *p;
      realData = true;
    }
    if (!dataDir.empty()) {
      stores = std::make_unique<core::StoreContext>(dataDir);
      std::string err;
      if (!stores->open(&err)) SDL_Log("Opening data in %s failed: %s", dataDir.string().c_str(), err.c_str());
      opts.userDataDir = dataDir.string();
      if (auto db = stores->db()) opts.settings = core::getSettings(*db);
    } else {
      SDL_Log("No SHIBA_USER_DATA_DIR set: running without data");
    }
  }
  ui::app().stores = stores.get();
  ui::app().onSettingsChanged = [](const shiba::AppSettings& s) {
    if (auto db = ui::app().db()) core::setSettings(*db, s);
  };
  if (!env("SHIBA_THEME").empty()) opts.settings.backgroundGradient = env("SHIBA_THEME");
  if (!env("SHIBA_LANG").empty()) opts.settings.language = env("SHIBA_LANG");
  if (!env("SHIBA_FONT").empty()) opts.settings.font = parseFont(env("SHIBA_FONT"));
  if (!env("SHIBA_ROUTE").empty()) opts.route = env("SHIBA_ROUTE");
  opts.debugPanel = env("SHIBA_DEBUG_PANEL") == "1";
  if (!ui::init(opts)) SDL_Log("UI init incomplete (assets at %s)", opts.assetsDir.c_str());
  // Screenshots leave it to the auth gate, which initialises lazily on its first frame.
  if (!offscreen && &ui::initAccounts != nullptr) ui::initAccounts();
  ui::app().sidebarCollapsed = env("SHIBA_SIDEBAR_COLLAPSED") == "1";
  ui::overlay::init();
  checkUpgradeNote(stores.get());

  OverlayWindow overlayWindow;
  g_overlay = &overlayWindow;

  int exitCode = 0;
  if (overlayShot) {
    ui::overlay::setForceHover(env("SHIBA_OVERLAY_HOVER") == "1");
    if (!env("SHIBA_OVERLAY_ACH").empty()) ui::overlay::showAchievementPopup(env("SHIBA_OVERLAY_ACH"));
    core::MainQueue::instance().drain();
    uint32_t bg = 0x5a6070;
    if (!env("SHIBA_OVERLAY_BG").empty()) bg = static_cast<uint32_t>(std::strtoul(env("SHIBA_OVERLAY_BG").c_str(), nullptr, 16));
    exitCode = overlayWindow.screenshot(overlayShotPath, bg) ? 0 : 1;
  } else if (screenshot) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    SDL_Texture* target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
    if (target == nullptr || !SDL_SetRenderTarget(renderer, target)) {
      SDL_Log("Off-screen target failed: %s", SDL_GetError());
      exitCode = 1;
    } else {
      // A few frames: fonts load glyphs on first use, textures upload, measured
      // layouts (modal height, right-aligned actions) settle, animations finish.
      for (int i = 0; i < 10; ++i) {
        SDL_PumpEvents();
        renderFrame(renderer, true);
        ui::endFrame();
      }
      exitCode = writeScreenshot(renderer, screenshotPath) ? 0 : 1;
      SDL_SetRenderTarget(renderer, nullptr);
    }
    if (target) SDL_DestroyTexture(target);
  } else {
    // ---- Background services (app.whenReady) ----
    Engine engine;
    if (auto db = ui::app().db()) engine.start(db);
    ui::services().liveAppUsage = [&engine] { return engine.liveAppUsage(); };
    ui::services().liveCodingSession = [&engine] { return engine.liveCodingSession(); };
    ui::services().heartbeatPort = [&engine] { return engine.heartbeatPort(); };
    ui::services().codeTrackerStatus = [&engine] { return engine.codeTrackerStatus(); };
    ui::services().resetCodeTracker = [&engine] { engine.resetCodeTracker(); };
    if (env("SHIBA_ALERTS_LOG_ONLY") != "1") platform::initNotifications();
    installAchievementNotifications();
    // applyLoginItemSetting(getSettings().launchAtLogin) only against the real
    // data folder: a development build must never register itself at login.
    if (realData) platform::setLoginItemEnabled(ui::app().settings().launchAtLogin);

    auto& bus = core::EventBus::instance();
    std::vector<core::EventBus::SubscriptionId> subscriptions;
    // Identity switch: close the sessions into the old database, restart on the new one.
    subscriptions.push_back(bus.subscribe(core::topics::kIdentityChanged, [&engine, &stores](const nlohmann::json&) {
      core::MainQueue::instance().post([&engine, &stores] {
        engine.stop();
        if (auto db = ui::app().db()) engine.start(db);
        checkUpgradeNote(stores.get());
      });
    }));
    subscriptions.push_back(bus.subscribe(core::topics::kSettingsChanged, [](const nlohmann::json&) {
      core::MainQueue::instance().post([] {
        if (g_overlay == nullptr) return;
        if (auto db = ui::app().db()) g_overlay->setEnabled(core::getSettings(*db).showTimerOverlay);
      });
    }));
    // overlay:open-timer: show the app and open the timer (AppLayout openTimer).
    subscriptions.push_back(bus.subscribe(core::topics::kOverlayOpenTimer, [](const nlohmann::json& p) {
      if (!p.is_object()) return;
      const std::string kind = p.value("kind", std::string());
      const std::string id = p.value("id", std::string());
      core::MainQueue::instance().post([kind, id] {
        showMainWindow();
        ui::navigate(kind == "timer" ? "/time-tracker" : "/clock/timers", {{"openTimerId", id}});
      });
    }));

    AppTray tray;
    tray.create(opts.assetsDir + "/tray-icon.png", [] { showMainWindow(); },
                [] {
                  SDL_Event quit{};
                  quit.type = SDL_EVENT_QUIT;
                  SDL_PushEvent(&quit);
                });
    // app.on('activate') (Dock icon click). Clicking the overlay can activate
    // the app too; that must not reopen the main window.
    installReopenHandler([] {
      if (g_overlay->interacting()) return;
      showMainWindow();
    });

    // Cold start with a deep link on the command line (Windows/Linux).
    if (auto url = platform::findDeepLink(args)) {
      const std::string link = *url;
      core::MainQueue::instance().post([link] { handleDeepLink(link); });
    }

    overlayWindow.setEnabled(ui::app().settings().showTimerOverlay);
    overlayWindow.setMainFocused(!launchedHidden);
    if (!launchedHidden) {
      SDL_ShowWindow(window);
      g_visible = true;
      g_pendingFrames = 3;
    }

    bool running = true;
    // SHIBA_LOOP_DEBUG=1 logs why each frame was rendered.
    const bool loopDebug = env("SHIBA_LOOP_DEBUG") == "1";
    uint32_t lastEventType = 0;
    bool timerFired = false;
    const SDL_WindowID mainId = SDL_GetWindowID(window);
    while (running) {
      // Main window: a screen's requested frame (ignored while hidden).
      int mainTimeout = ui::takeRedrawTimeout();
      if (mainTimeout == 0 && g_visible) {
        g_pendingFrames = std::max(g_pendingFrames, 1);
        timerFired = true;
      }
      int timeout = overlayWindow.timeoutMs();
      if (g_visible) timeout = (g_pendingFrames > 0) ? 0 : minTimeout(timeout, mainTimeout);

      SDL_Event ev;
      bool got;
      if (timeout == 0) got = SDL_PollEvent(&ev);
      else if (timeout < 0) got = SDL_WaitEvent(&ev);  // nothing scheduled: sleep until an event
      else got = SDL_WaitEventTimeout(&ev, timeout);
      if (got) {
        do {
          if (ev.type == g_wakeEvent) {
            g_wakePending = false;
            g_pendingFrames = std::max(g_pendingFrames, 1);
            continue;
          }
          SDL_Window* evWindow = SDL_GetWindowFromEvent(&ev);
          if (overlayWindow.ownsWindow(evWindow)) {
            overlayWindow.processEvent(ev);
            continue;
          }
          ImGui_ImplSDL3_ProcessEvent(&ev);
          lastEventType = ev.type;
          const bool isMain = evWindow != nullptr && SDL_GetWindowID(evWindow) == mainId;
          switch (ev.type) {
            case SDL_EVENT_QUIT:
              running = false;
              break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
              // index.ts 'close': hide instead of destroying; tracking continues.
              if (isMain) SDL_HideWindow(window);
              break;
            case SDL_EVENT_WINDOW_HIDDEN:
            case SDL_EVENT_WINDOW_MINIMIZED:
              if (isMain) {
                g_visible = false;
                overlayWindow.setMainFocused(false);
                if (&ui::accountsOnWindowHidden != nullptr) ui::accountsOnWindowHidden();
              }
              break;
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_EXPOSED:
              if (isMain) g_visible = true;
              break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
              // A press on the overlay can activate the app and focus the main
              // window; the overlay stays up for that interaction.
              if (isMain && !overlayWindow.interacting()) overlayWindow.setMainFocused(true);
              break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
              if (isMain) overlayWindow.setMainFocused(false);
              break;
            case SDL_EVENT_DROP_FILE:
              // macOS: SDL turns the kAEGetURL Apple Event (open-url) into a drop.
              if (ev.drop.data != nullptr && platform::isDeepLink(ev.drop.data)) handleDeepLink(ev.drop.data);
              break;
            case SDL_EVENT_DISPLAY_ADDED:
            case SDL_EVENT_DISPLAY_REMOVED:
            case SDL_EVENT_DISPLAY_MOVED:
            case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED:
            case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
              overlayWindow.displaysChanged();
              break;
            default:
              break;
          }
          // ImGui needs a second frame after input for hover/active state to settle.
          if (isMain || evWindow == nullptr) g_pendingFrames = std::max(g_pendingFrames, 2);
        } while (SDL_PollEvent(&ev));
      }

      // Posted work runs even while hidden (identity switch, deep links...).
      core::MainQueue::instance().drain();
      overlayWindow.update();

      if (!g_visible) {
        // Hidden or minimised: no rendering at all.
        g_pendingFrames = 0;
        continue;
      }
      if (ui::takeRedrawTimeout() == 0) {
        g_pendingFrames = std::max(g_pendingFrames, 1);
        timerFired = true;
      }
      if (g_pendingFrames <= 0) continue;
      if (loopDebug) {
        SDL_Log("frame: pending=%d lastEvent=0x%x timer=%d", g_pendingFrames, lastEventType, timerFired ? 1 : 0);
        lastEventType = 0;
        timerFired = false;
      }
      --g_pendingFrames;
      ImGui::SetCurrentContext(mainContext);
      renderFrame(renderer, false);
      SDL_RenderPresent(renderer);
      ui::endFrame();
    }

    // before-quit: overlay first, then the trackers close their sessions.
    for (auto id : subscriptions) bus.unsubscribe(id);
    if (&ui::accountsOnQuit != nullptr) ui::accountsOnQuit();
    overlayWindow.destroy();
    engine.shutdown();
    ui::services().liveAppUsage = nullptr;
    ui::services().liveCodingSession = nullptr;
    ui::services().heartbeatPort = nullptr;
    ui::services().codeTrackerStatus = nullptr;
    ui::services().resetCodeTracker = nullptr;
    tray.destroy();
    platform::shutdownNotifications();
  }

  overlayWindow.destroy();
  g_overlay = nullptr;
  ImGui::SetCurrentContext(mainContext);
  // Every mode: the auth gate starts the accounts worker threads lazily on the
  // first frame (screenshots included), and a static std::thread still joinable
  // at exit ends the process in std::terminate.
  if (&ui::shutdownAccounts != nullptr) ui::shutdownAccounts();
  ui::shutdown();
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext(mainContext);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return exitCode;
}
