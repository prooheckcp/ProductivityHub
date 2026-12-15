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
// SHIBA_LOOP_DEBUG=1 (log why each frame rendered), SHIBA_RENDER_STATS=1 (draw
// counts per second), SHIBA_STOCK_RENDER=1 (stock ImGui SDL_Renderer backend),
// SHIBA_GLASS=0 (no cached backdrop texture), SHIBA_GLASS_BLUR=0 (no
// blurred copy: the sidebar turns near-solid), --hidden (start in the tray).
// SHIBA_BENCH_HIDE_AFTER_MS=<ms> (with the next one): stop drawing then, as a
// hidden window does, to measure the app out of sight.
// SHIBA_BENCH_OFFSCREEN=1 (dev builds): the normal live loop and pacing, but the
// window stays hidden and every frame renders into an off-screen target of the
// window's pixel size (flushed instead of presented); no tray, no overlay. For
// CPU measurements without putting a window on screen.
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif
#include <cstdio>
#include <ctime>
#include <chrono>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "app_shell.hpp"
#include "engine.hpp"
#include "overlay_window.hpp"
#include "quit_signals.hpp"
#include "render_draw_data.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/importer.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/platform/login_item.hpp"
#include "shiba/platform/memory.hpp"
#include "shiba/platform/notifications.hpp"
#include "shiba/platform/url_scheme.hpp"
#include "shiba/platform/app.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/memory_trim.hpp"
#include "shiba/ui/overlay.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/services.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/ui.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/modal.hpp"
#include "shiba/ui/accounts.hpp"
#include "tray.hpp"
#include "window_chrome.hpp"
#if !defined(SHIBA_RELEASE_IDENTITY)
#include "qa/qa_harness.hpp"  // dev builds: SHIBA_QA_SCRIPT scripted-input mode
#endif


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
bool g_benchOffscreen = false;  // SHIBA_BENCH_OFFSCREEN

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

// ImGui draw data -> SDL_Renderer (render_draw_data.hpp: linear-cost replacement for
// the stock backend; SHIBA_STOCK_RENDER=1 uses the stock one, for comparisons).
void drawImGui(ImDrawData* dd, SDL_Renderer* r) {
  static const bool stock = env("SHIBA_STOCK_RENDER") == "1";
  if (stock) ImGui_ImplSDLRenderer3_RenderDrawData(dd, r);
  else renderImGuiDrawData(dd, r);
}

// ---- Glass backdrop (ui/glass.hpp) ------------------------------------------------------
// The window background is rendered into `sharp` at window pixel size only when
// it changes (theme, resize, animated-scene frame), then reduced to 1/8 of the
// window in points with box-filter passes (a 4x step is four bilinear taps: the
// same 4x4 average two 2x halvings give, in one render pass instead of two), then
// three Kawase passes (5 taps each, offsets 0.5 / 1.5 / 2.5 texels). Glass panels
// sample `blurA`; the main pass draws `sharp` as the background quad. (Drawing the
// background straight into the main pass and blurring a half-size copy was tried:
// it submits a busy scene twice, which costs more than the passes it saves.)
// Only the sidebar samples the blur, so it is skipped while the sidebar is
// hidden, and over an animated scene it follows at most every kBlurEveryMs: at
// this radius the difference does not show. SHIBA_GLASS_BLUR=0 turns it off.

constexpr Uint64 kBlurEveryMs = 66;

struct GlassPipeline {
  SDL_Texture* sharp = nullptr;
  std::vector<SDL_Texture*> chain;
  std::vector<int> chainStep;  // 1: 2x halving, 2: 4x reduction
  SDL_Texture* blurA = nullptr;
  SDL_Texture* blurB = nullptr;
  int w = 0, h = 0, shift = 0;
  bool failed = false;
  bool blurValid = false;  // blurA holds some version of the background
  bool blurStale = false;  // ... but an older one than `sharp`
  Uint64 blurredAt = 0;

  static SDL_Texture* make(SDL_Renderer* r, int tw, int th) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, std::max(1, tw), std::max(1, th));
    if (t != nullptr) {
      SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
      SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    return t;
  }

  void destroy() {
    for (SDL_Texture* t : chain) SDL_DestroyTexture(t);
    chain.clear();
    chainStep.clear();
    if (sharp) SDL_DestroyTexture(sharp);
    if (blurA) SDL_DestroyTexture(blurA);
    if (blurB) SDL_DestroyTexture(blurB);
    sharp = blurA = blurB = nullptr;
    w = h = shift = 0;
    blurValid = blurStale = false;
  }

  // (Re)creates the targets for a window of pw x ph pixels at `density` pixels
  // per point. Without `blur` only `sharp` exists (the flat skin needs no blur:
  // no downsample chain, no Kawase passes, no GPU time).
  bool ensure(SDL_Renderer* r, int pw, int ph, float density, bool blur) {
    if (pw <= 0 || ph <= 0 || failed) return false;
    const int s = blur ? 3 + (density >= 2.5f ? 2 : density >= 1.5f ? 1 : 0) : 0;  // 1/8 of the window in points
    if (sharp != nullptr && pw == w && ph == h && s == shift) return true;
    destroy();
    w = pw;
    h = ph;
    shift = s;
    auto at = [&](int k, int& tw, int& th) {
      tw = (pw + (1 << k) - 1) >> k;
      th = (ph + (1 << k) - 1) >> k;
    };
    int tw = 0, th = 0;
    sharp = make(r, pw, ph);
    bool ok = sharp != nullptr;
    for (int cur = 0; cur < s && ok;) {
      const int step = s - cur >= 2 ? 2 : 1;
      cur += step;
      at(cur, tw, th);
      SDL_Texture* t = make(r, tw, th);
      ok = t != nullptr;
      if (t) chain.push_back(t), chainStep.push_back(step);
    }
    if (ok && blur) {
      at(s, tw, th);
      blurA = make(r, tw, th);
      blurB = make(r, tw, th);
      ok = blurA != nullptr && blurB != nullptr;
    }
    if (!ok) {
      SDL_Log("Glass targets failed (%s): glass falls back to plain tints", SDL_GetError());
      destroy();
      failed = true;
    }
    return ok;
  }

  static void copy(SDL_Renderer* r, SDL_Texture* src, const SDL_FRect* dst, SDL_BlendMode mode, float alpha) {
    SDL_SetTextureBlendMode(src, mode);
    SDL_SetTextureAlphaModFloat(src, alpha);
    SDL_RenderTexture(r, src, nullptr, dst);
  }

  // Four taps at +-o target pixels from the centre, averaged by progressive
  // blending (weights 1, 1/2, 1/3, 1/4). Kawase: plus the centre tap first.
  static void taps(SDL_Renderer* r, SDL_Texture* src, SDL_Texture* dst, float o, bool centre) {
    float dw = 0, dh = 0;
    SDL_GetTextureSize(dst, &dw, &dh);
    SDL_SetRenderTarget(r, dst);
    SDL_SetRenderScale(r, 1.0f, 1.0f);
    if (centre) copy(r, src, nullptr, SDL_BLENDMODE_NONE, 1.0f);
    for (int k = 0; k < 4; ++k) {
      const SDL_FRect d{(k & 1) ? o : -o, (k & 2) ? o : -o, dw, dh};
      const int n = k + (centre ? 2 : 1);
      copy(r, src, &d, n == 1 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND, 1.0f / static_cast<float>(n));
    }
  }

  // 2x: one bilinear tap per target pixel averages 2x2 source texels.
  // 4x: taps one source texel either side of the 4x4 block centre (+-1/4 target
  // pixel) each average a 2x2 quarter of the block.
  static void reduce(SDL_Renderer* r, SDL_Texture* src, SDL_Texture* dst, int step) {
    if (step == 2) {
      taps(r, src, dst, 0.25f, false);
      return;
    }
    SDL_SetRenderTarget(r, dst);
    SDL_SetRenderScale(r, 1.0f, 1.0f);
    copy(r, src, nullptr, SDL_BLENDMODE_NONE, 1.0f);
  }

  void render(SDL_Renderer* r, ImDrawData* dd) {
    SDL_Texture* prev = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, sharp);
    SDL_SetRenderScale(r, dd->FramebufferScale.x, dd->FramebufferScale.y);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    drawImGui(dd, r);
    SDL_SetRenderTarget(r, prev);
    blurStale = blurA != nullptr;
    if (!ui::app().sidebarCollapsed && !ui::app().wallpaperOnly) refreshBlur(r);
    SDL_SetTextureBlendMode(sharp, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaModFloat(sharp, 1.0f);
  }

  // Brings the blur up to date with `sharp`, unless it was done a moment ago.
  void refreshBlur(SDL_Renderer* r) {
    if (!blurStale) return;
    const Uint64 now = SDL_GetTicks();
    if (blurValid && now - blurredAt < kBlurEveryMs) {
      ui::requestRedrawIn(static_cast<int>(kBlurEveryMs - (now - blurredAt)) + 1);
      return;
    }
    blurStale = false;
    blurValid = true;
    blurredAt = now;
    SDL_Texture* prev = SDL_GetRenderTarget(r);
    SDL_Texture* src = sharp;
    for (size_t i = 0; i < chain.size(); ++i) {
      reduce(r, src, chain[i], chainStep[i]);
      src = chain[i];
    }
    taps(r, src, blurA, 0.5f, true);
    taps(r, blurA, blurB, 1.5f, true);
    taps(r, blurB, blurA, 2.5f, true);
    // Sampled by the main pass with ordinary alpha blending.
    for (SDL_Texture* t : chain) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND), SDL_SetTextureAlphaModFloat(t, 1.0f);
    for (SDL_Texture* t : {sharp, blurA, blurB}) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND), SDL_SetTextureAlphaModFloat(t, 1.0f);
    SDL_SetRenderTarget(r, prev);
  }
};
GlassPipeline g_glass;

// Before ImGui::NewFrame(): targets sized to the window, handed to the UI.
void prepareGlass(SDL_Renderer* renderer) {
  SDL_Window* window = SDL_GetRenderWindow(renderer);
  int lw = 0, lh = 0, pw = 0, ph = 0;
  SDL_GetWindowSize(window, &lw, &lh);
  SDL_GetWindowSizeInPixels(window, &pw, &ph);
  static const bool disabled = env("SHIBA_GLASS") == "0";  // no cached backdrop, for comparisons
  static const bool blur = env("SHIBA_GLASS_BLUR") != "0";
  ui::glass_backend::Targets t;
  if (!disabled && lw > 0 && g_glass.ensure(renderer, pw, ph, static_cast<float>(pw) / static_cast<float>(lw), blur)) {
    t.sharp = static_cast<ImTextureID>(reinterpret_cast<intptr_t>(g_glass.sharp));
    if (g_glass.blurA != nullptr) t.blurred = static_cast<ImTextureID>(reinterpret_cast<intptr_t>(g_glass.blurA));
    t.pixelSize = ImVec2(static_cast<float>(pw), static_cast<float>(ph));
  }
  ui::glass_backend::setTargets(t);
}

// ---- Rendering ---------------------------------------------------------------------------

void renderFrame(SDL_Renderer* renderer, bool fixedStep) {
  core::MainQueue::instance().drain();
  ui::beginFrame();
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  if (static const bool scaleDebug = env("SHIBA_SCALE_DEBUG") == "1"; scaleDebug) {
    SDL_Window* w = SDL_GetRenderWindow(renderer);
    if (static int chromeLogs = 0; chromeLogs++ < 3) logWindowChrome(w);
    int lw = 0, lh = 0, pw = 0, ph = 0, ow = 0, oh = 0;
    SDL_GetWindowSize(w, &lw, &lh);
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
    char buf[256];
    std::snprintf(buf, sizeof buf, "win %dx%d px %dx%d out %dx%d displayScale %.2f density %.2f io.fb %.2f", lw, lh, pw, ph, ow, oh,
                  SDL_GetWindowDisplayScale(w), SDL_GetWindowPixelDensity(w), ImGui::GetIO().DisplayFramebufferScale.x);
    static std::string last;
    if (last != buf) SDL_Log("[scale] %s", buf), last = buf;
  }
  prepareGlass(renderer);
  // Screenshot frames advance 100ms each so entrance animations finish.
  if (fixedStep || g_benchOffscreen) {
    ImGuiIO& io = ImGui::GetIO();
    if (fixedStep) io.DeltaTime = 0.1f;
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
  // The background changed: refresh the glass backdrop before the main pass samples it.
  if (ImDrawData* backdrop = ui::glass_backend::pendingBackdrop()) {
    g_glass.render(renderer, backdrop);
    ui::glass_backend::backdropRendered();
  } else if (!ui::app().sidebarCollapsed && !ui::app().wallpaperOnly) {
    g_glass.refreshBlur(renderer);
  }
  // ImGui works in window points; the renderer draws in pixels (also sets the
  // off-screen target's own view scale in screenshot mode).
  const ImVec2 fbScale = ImGui::GetIO().DisplayFramebufferScale;
  SDL_SetRenderScale(renderer, fbScale.x, fbScale.y);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderClear(renderer);
  drawImGui(ImGui::GetDrawData(), renderer);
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

// The window has been out of sight for a while: drop everything that only
// matters on screen (window-sized targets, scene bakes, decoded images, the
// stats snapshot). The first frame after it comes back rebuilds what it needs.
constexpr Uint64 kTrimAfterMs = 15 * 1000;

void trimWhileHidden(SDL_Renderer* renderer) {
  ui::trimMemory();
  g_glass.destroy();
  ui::glass_backend::setTargets({});
  ui::invalidateBackdrop();
  // No frame follows, so the backend is told directly to destroy the textures
  // just released.
  ImVector<ImTextureData*>& textures = ImGui::GetPlatformIO().Textures;
  for (ImTextureData* tex : textures) {
    if (!tex->WantDestroyNextFrame || tex->Status == ImTextureStatus_Destroyed) continue;
    tex->SetStatus(ImTextureStatus_WantDestroy);
    ImGui_ImplSDLRenderer3_UpdateTexture(tex);
  }
  textures.resize(0);  // rebuilt by the next frame; some of these are deleted now
  ui::endFrame();
  SDL_FlushRenderer(renderer);
  platform::releaseFreeMemory();
  SDL_Log("[memory] trimmed while out of sight");
}

OverlayWindow::Placement overlayPlacement(const shiba::AppSettings& s) {
  OverlayWindow::Placement p;
  p.corner = OverlayWindow::parseCorner(s.overlayCorner).value_or(OverlayWindow::Corner::BottomRight);
  p.display = s.overlayDisplay;
  return p;
}

int minTimeout(int a, int b) {
  if (a < 0) return b;
  if (b < 0) return a;
  return std::min(a, b);
}

}  // namespace

// The packaged app has no console: its log goes to <userData>/logs/shiba.log
// (stderr too, so core/net messages land there). Kept under ~2 MB by rotating
// to shiba.log.1 at startup. Runs from a terminal keep logging to the terminal.
void startFileLog(const std::filesystem::path& dir) {
#if defined(_WIN32)
  if (_isatty(_fileno(stderr))) return;
#else
  if (isatty(STDERR_FILENO)) return;
#endif
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const auto file = dir / "shiba.log";
  if (std::filesystem::exists(file, ec) && std::filesystem::file_size(file, ec) > 2u * 1024 * 1024)
    std::filesystem::rename(file, dir / "shiba.log.1", ec);
  if (std::freopen(file.string().c_str(), "a", stderr) == nullptr) return;
  std::setvbuf(stderr, nullptr, _IOLBF, 0);
  SDL_SetLogOutputFunction(
      [](void*, int, SDL_LogPriority, const char* message) {
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
        std::fprintf(stderr, "%s %s\n", stamp, message);
      },
      nullptr);
  SDL_Log("---- Shiba Track started ----");
}

int main(int argc, char** argv) {
  watchQuitSignals();
#if !defined(SHIBA_RELEASE_IDENTITY)
  const std::string qaScript = qa::prepare();  // "" unless SHIBA_QA_SCRIPT is set
#else
  const std::string qaScript;
#endif
  const bool qaMode = !qaScript.empty();
  const std::string screenshotPath = qaMode ? std::string() : env("SHIBA_SCREENSHOT");
  const std::string overlayShotPath = qaMode ? std::string() : env("SHIBA_OVERLAY_SCREENSHOT");
  const bool screenshot = !screenshotPath.empty();
  const bool overlayShot = !overlayShotPath.empty();
  const bool offscreen = screenshot || overlayShot || qaMode;
  g_upgradeNoteAllowed = !offscreen || env("SHIBA_DEBUG_STATE") == "upgrade-note";
#if !defined(SHIBA_RELEASE_IDENTITY)
  g_benchOffscreen = !offscreen && env("SHIBA_BENCH_OFFSCREEN") == "1";
#endif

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
  // Bench runs never take focus or show a Dock icon.
  if (g_benchOffscreen) SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  // loginItem.ts wasLaunchedHidden(): start in the tray.
  const bool launchedHidden = !offscreen && platform::wasLaunchedHidden(argc, argv);
  if (!offscreen) platform::registerUrlScheme();  // registerAuthProtocol(); no-op on macOS (Info.plist)

  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  if (offscreen || launchedHidden || g_benchOffscreen) flags |= SDL_WINDOW_HIDDEN;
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
#if defined(SHIBA_RELEASE_IDENTITY)
    } else if (true) {  // shipping build: the real data folder is the default
#else
    } else if (env("SHIBA_ALLOW_REAL_DATA") == "1") {
#endif
      if (auto p = core::resolveUserDataDir()) dataDir = *p;
      realData = true;
    }
    if (!dataDir.empty()) {
      if (!offscreen) startFileLog(dataDir / "logs");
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
  if (!offscreen) ui::initAccounts();
  ui::app().sidebarCollapsed = env("SHIBA_SIDEBAR_COLLAPSED") == "1";
  ui::overlay::init();
  checkUpgradeNote(stores.get());

  OverlayWindow overlayWindow;
  g_overlay = &overlayWindow;

  int exitCode = 0;
  if (qaMode) {
#if !defined(SHIBA_RELEASE_IDENTITY)
    exitCode = qa::run(qaScript, window, renderer, qa::Callbacks{&renderFrame, &writeScreenshot});
#endif
  } else if (overlayShot) {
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
        if (auto db = ui::app().db()) {
          const shiba::AppSettings s = core::getSettings(*db);
          g_overlay->setEnabled(s.showTimerOverlay);
          g_overlay->setPlacement(overlayPlacement(s));
        }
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
    if (!g_benchOffscreen)
      tray.create(opts.assetsDir + "/tray-icon.png", [] { showMainWindow(); },
                [] {
                  SDL_Event quit{};
                  quit.type = SDL_EVENT_QUIT;
                  SDL_PushEvent(&quit);
                });
    // app.on('activate') (Dock icon click). Clicking the overlay can activate
    // the app too; that must not reopen the main window.
    installReopenHandler([] {
      if (g_benchOffscreen || g_overlay->interacting()) return;
      showMainWindow();
    });
    // Dev check of the hidden start: show the window after a delay, as a tray click would.
    if (const std::string ms = env("SHIBA_SHOW_AFTER_MS"); !ms.empty()) {
      SDL_AddTimer(static_cast<Uint32>(std::atoi(ms.c_str())), [](void*, SDL_TimerID, Uint32) -> Uint32 {
        core::MainQueue::instance().post([] { showMainWindow(); });
        return 0;
      }, nullptr);
    }

    // Cold start with a deep link on the command line (Windows/Linux).
    if (auto url = platform::findDeepLink(args)) {
      const std::string link = *url;
      core::MainQueue::instance().post([link] { handleDeepLink(link); });
    }

    overlayWindow.setPlacement(overlayPlacement(ui::app().settings()));
    // A drop saves the corner and screen (this computer only; never synced).
    overlayWindow.onPlacementChanged = [](const OverlayWindow::Placement& p) {
      auto db = ui::app().db();
      if (!db) return;
      core::AppSettingsPatch patch;
      patch.overlayCorner = OverlayWindow::cornerName(p.corner);
      patch.overlayDisplay = p.display;
      core::updateSettings(*db, patch);
    };
    overlayWindow.setEnabled(!g_benchOffscreen && ui::app().settings().showTimerOverlay);
    overlayWindow.setMainFocused(!launchedHidden);
    SDL_Texture* benchTarget = nullptr;
    if (g_benchOffscreen) {
      int bw = 0, bh = 0;
      SDL_GetWindowSizeInPixels(window, &bw, &bh);
      benchTarget = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, bw, bh);
      g_visible = true;  // renders as if shown
      g_pendingFrames = 3;
      SDL_Log("bench: off-screen %dx%d", bw, bh);
    } else if (!launchedHidden) {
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
    // On screen and not completely covered by other windows.
    bool occluded = false;
    const auto inSight = [&occluded] { return g_visible && !occluded; };
    Uint64 outOfSightSince = 0;  // 0: in sight, or already trimmed
    bool drewSinceTrim = false;
    // SHIBA_BENCH_HIDE_AFTER_MS: an off-screen run goes "out of sight" by itself.
    const Uint64 benchHideAt = g_benchOffscreen ? static_cast<Uint64>(std::atoi(env("SHIBA_BENCH_HIDE_AFTER_MS").c_str())) : 0;
    // SHIBA_BENCH_SHOW_AFTER_MS brings it back; SHIBA_BENCH_SHOT=<png> saves what
    // it then draws, two seconds later, and quits.
    const Uint64 benchShowAt = benchHideAt != 0 ? static_cast<Uint64>(std::atoi(env("SHIBA_BENCH_SHOW_AFTER_MS").c_str())) : 0;
    while (running) {
      if (benchHideAt != 0) {
        const Uint64 now = SDL_GetTicks();
        const bool back = benchShowAt != 0 && now > benchShowAt;
        if (occluded && back) g_pendingFrames = 3;
        occluded = now > benchHideAt && !back;
        if (back && now > benchShowAt + 2000 && benchTarget != nullptr && !env("SHIBA_BENCH_SHOT").empty()) {
          SDL_SetRenderTarget(renderer, benchTarget);
          writeScreenshot(renderer, env("SHIBA_BENCH_SHOT"));
          SDL_SetRenderTarget(renderer, nullptr);
          break;
        }
      }
      if (inSight()) {
        outOfSightSince = 0;
      } else if (drewSinceTrim) {
        const Uint64 now = SDL_GetTicks();
        if (outOfSightSince == 0) outOfSightSince = now;
        if (now - outOfSightSince >= kTrimAfterMs) {
          ImGui::SetCurrentContext(mainContext);
          trimWhileHidden(renderer);
          drewSinceTrim = false;
          outOfSightSince = 0;
        }
      }
      // Main window: a screen's requested frame (ignored while hidden).
      int mainTimeout = ui::takeRedrawTimeout();
      if (mainTimeout == 0 && inSight()) {
        g_pendingFrames = std::max(g_pendingFrames, 1);
        timerFired = true;
      }
      int timeout = overlayWindow.timeoutMs();
      if (inSight()) timeout = (g_pendingFrames > 0) ? 0 : minTimeout(timeout, mainTimeout);
      if (outOfSightSince != 0)
        timeout = minTimeout(timeout, static_cast<int>(kTrimAfterMs - std::min(kTrimAfterMs, SDL_GetTicks() - outOfSightSince)) + 1);
      if (benchHideAt != 0) timeout = minTimeout(timeout, 100);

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
                ui::accountsOnWindowHidden();
              }
              break;
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_EXPOSED:
              if (isMain) {
                g_visible = true;
                occluded = false;
              }
              break;
            case SDL_EVENT_WINDOW_OCCLUDED:
              if (isMain && !g_benchOffscreen) occluded = true;  // a bench window is always hidden
              break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
              if (isMain) occluded = false;
              break;
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_WHEEL:
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_TEXT_INPUT:
              ui::noteUserInput();
              break;
            case SDL_EVENT_RENDER_TARGETS_RESET:
            case SDL_EVENT_RENDER_DEVICE_RESET:
              ui::invalidateBackdrop();  // target contents are gone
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
      overlayWindow.setMainFocused(g_visible && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0);
      overlayWindow.update();

      if (!inSight()) {
        // Hidden, minimised or covered: no rendering at all.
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
      drewSinceTrim = true;
      ImGui::SetCurrentContext(mainContext);
      if (benchTarget != nullptr) {
        SDL_SetRenderTarget(renderer, benchTarget);
        renderFrame(renderer, false);
        SDL_FlushRenderer(renderer);
        SDL_SetRenderTarget(renderer, nullptr);
      } else {
        renderFrame(renderer, false);
        SDL_RenderPresent(renderer);
      }
      ui::endFrame();
    }

    // before-quit: overlay first, then the trackers close their sessions.
    for (auto id : subscriptions) bus.unsubscribe(id);
    ui::accountsOnQuit();
    overlayWindow.destroy();
    engine.shutdown();
    ui::services().liveAppUsage = nullptr;
    ui::services().liveCodingSession = nullptr;
    ui::services().heartbeatPort = nullptr;
    ui::services().codeTrackerStatus = nullptr;
    ui::services().resetCodeTracker = nullptr;
    tray.destroy();
    if (benchTarget != nullptr) SDL_DestroyTexture(benchTarget);
    platform::shutdownNotifications();
  }

  overlayWindow.destroy();
  g_overlay = nullptr;
  ImGui::SetCurrentContext(mainContext);
  // Every mode: the auth gate starts the accounts worker threads lazily on the
  // first frame (screenshots included), and a static std::thread still joinable
  // at exit ends the process in std::terminate.
  ui::shutdownAccounts();
  ui::glass_backend::shutdown();
  ui::shutdown();
  g_glass.destroy();
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext(mainContext);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return exitCode;
}
