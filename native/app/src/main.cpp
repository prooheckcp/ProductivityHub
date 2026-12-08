// Shiba Track: window, event loop and UI wiring.
//
// The loop renders only when something changed (native/ARCHITECTURE.md section
// 4): it sleeps in SDL_WaitEvent / SDL_WaitEventTimeout until input arrives, a
// worker wakes it through EventBus / MainQueue, or a screen asked for a frame
// with ui::requestRedrawIn().
//
// Screenshot mode (SHIBA_SCREENSHOT=<out.png>) renders one route off-screen into
// a texture and writes it as a PNG, never touching the screen:
//   SHIBA_ROUTE   route to render (default "/")
//   SHIBA_THEME   gradient id (default "indigo")
//   SHIBA_LANG    en | ja | zh | pt | es (default: system)
//   SHIBA_FONT    system | serif | rounded | mono | comic | arial
//   SHIBA_SIDEBAR_COLLAPSED=1
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/ui.hpp"
#include "quit_signals.hpp"
#include "window_chrome.hpp"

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
  return shiba::ui::isWindowDragPoint(static_cast<float>(area->x), static_cast<float>(area->y)) ? SDL_HITTEST_DRAGGABLE
                                                                                                 : SDL_HITTEST_NORMAL;
}

void renderFrame(SDL_Renderer* renderer, bool fixedStep) {
  shiba::core::MainQueue::instance().drain();
  shiba::ui::beginFrame();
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
  shiba::ui::drawFrame();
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
  const bool ok = shiba::ui::writePng(path, rgba->w, rgba->h, pixels.data());
  SDL_DestroySurface(rgba);
  return ok;
}

}  // namespace

int main(int, char**) {
  watchQuitSignals();
  const std::string screenshotPath = env("SHIBA_SCREENSHOT");
  const bool screenshot = !screenshotPath.empty();

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (screenshot) flags |= SDL_WINDOW_HIDDEN;
  SDL_Window* window = SDL_CreateWindow("Shiba Track", 1200, 800, flags);
  if (window == nullptr) {
    SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
    return 1;
  }
  SDL_SetWindowMinimumSize(window, 860, 560);
  applyWindowChrome(window);
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  if (renderer == nullptr) {
    SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
    return 1;
  }
  if (!screenshot) SDL_SetRenderVSync(renderer, 1);
  SDL_SetWindowHitTest(window, hitTest, nullptr);

  g_wakeEvent = SDL_RegisterEvents(1);
  shiba::core::EventBus::instance().setWakeHook(wakeLoop);
  shiba::core::MainQueue::instance().setWakeHook(wakeLoop);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);

  shiba::ui::InitOptions opts;
  opts.assetsDir = findAssetsDir();
  // Until cutover the real data folder is only opened when explicitly allowed:
  // development runs must point SHIBA_USER_DATA_DIR at a scratch copy.
  std::unique_ptr<shiba::core::StoreContext> stores;
  {
    std::filesystem::path dataDir;
    if (!env("SHIBA_USER_DATA_DIR").empty()) {
      dataDir = env("SHIBA_USER_DATA_DIR");
    } else if (env("SHIBA_ALLOW_REAL_DATA") == "1") {
      if (auto p = shiba::core::resolveUserDataDir()) dataDir = *p;
    }
    if (!dataDir.empty()) {
      stores = std::make_unique<shiba::core::StoreContext>(dataDir);
      std::string err;
      if (!stores->open(&err)) SDL_Log("Opening data in %s failed: %s", dataDir.string().c_str(), err.c_str());
      opts.userDataDir = dataDir.string();
      if (auto db = stores->db()) opts.settings = shiba::core::getSettings(*db);
    } else {
      SDL_Log("No SHIBA_USER_DATA_DIR set: running without data");
    }
  }
  shiba::ui::app().stores = stores.get();
  shiba::ui::app().onSettingsChanged = [](const shiba::AppSettings& s) {
    if (auto db = shiba::ui::app().db()) shiba::core::setSettings(*db, s);
  };
  if (!env("SHIBA_THEME").empty()) opts.settings.backgroundGradient = env("SHIBA_THEME");
  if (!env("SHIBA_LANG").empty()) opts.settings.language = env("SHIBA_LANG");
  if (!env("SHIBA_FONT").empty()) opts.settings.font = parseFont(env("SHIBA_FONT"));
  if (!env("SHIBA_ROUTE").empty()) opts.route = env("SHIBA_ROUTE");
  opts.debugPanel = env("SHIBA_DEBUG_PANEL") == "1";
  if (!shiba::ui::init(opts)) SDL_Log("UI init incomplete (assets at %s)", opts.assetsDir.c_str());
  shiba::ui::app().sidebarCollapsed = env("SHIBA_SIDEBAR_COLLAPSED") == "1";

  int exitCode = 0;
  if (screenshot) {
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
        shiba::ui::endFrame();
      }
      exitCode = writeScreenshot(renderer, screenshotPath) ? 0 : 1;
      SDL_SetRenderTarget(renderer, nullptr);
    }
    if (target) SDL_DestroyTexture(target);
  } else {
    SDL_ShowWindow(window);
    bool running = true;
    bool visible = true;
    int pendingFrames = 3;
    // SHIBA_LOOP_DEBUG=1 logs why each frame was rendered.
    const bool loopDebug = env("SHIBA_LOOP_DEBUG") == "1";
    uint32_t lastEventType = 0;
    bool timerFired = false;
    while (running) {
      SDL_Event ev;
      bool got;
      if (pendingFrames > 0) {
        got = SDL_PollEvent(&ev);
      } else {
        const int timeout = shiba::ui::takeRedrawTimeout();
        if (timeout == 0) {
          pendingFrames = 1;
          timerFired = true;
          got = SDL_PollEvent(&ev);
        } else if (timeout < 0) {
          got = SDL_WaitEvent(&ev);  // nothing scheduled: sleep until an event
        } else {
          got = SDL_WaitEventTimeout(&ev, timeout);
          if (!got) {
            pendingFrames = 1;  // the requested frame is due
            timerFired = true;
          }
        }
      }
      if (got) {
        do {
          if (ev.type == g_wakeEvent) {
            g_wakePending = false;
            pendingFrames = std::max(pendingFrames, 1);
            continue;
          }
          ImGui_ImplSDL3_ProcessEvent(&ev);
          lastEventType = ev.type;
          switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
              running = false;
              break;
            case SDL_EVENT_WINDOW_HIDDEN:
            case SDL_EVENT_WINDOW_MINIMIZED:
              visible = false;
              break;
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_EXPOSED:
              visible = true;
              break;
            default:
              break;
          }
          // ImGui needs a second frame after input for hover/active state to settle.
          pendingFrames = std::max(pendingFrames, 2);
        } while (SDL_PollEvent(&ev));
      }
      if (shiba::ui::takeRedrawTimeout() == 0) {
        pendingFrames = std::max(pendingFrames, 1);
        timerFired = true;
      }
      if (pendingFrames <= 0) continue;
      if (!visible) {
        // Hidden or minimised: no rendering at all. Keep draining posted work.
        shiba::core::MainQueue::instance().drain();
        pendingFrames = 0;
        continue;
      }
      if (loopDebug) {
        SDL_Log("frame: pending=%d lastEvent=0x%x timer=%d", pendingFrames, lastEventType, timerFired ? 1 : 0);
        lastEventType = 0;
        timerFired = false;
      }
      --pendingFrames;
      renderFrame(renderer, false);
      SDL_RenderPresent(renderer);
      shiba::ui::endFrame();
    }
  }

  shiba::ui::shutdown();
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return exitCode;
}
