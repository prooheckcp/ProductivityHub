#include "overlay_window.hpp"

#include "render_draw_data.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

#include "shiba/platform/overlay.hpp"
#include "shiba/ui/overlay.hpp"
#include "shiba/ui/quick_timers.hpp"
#include "shiba/ui/ui.hpp"

namespace overlay = shiba::ui::overlay;

namespace {

// The cards keep this distance from the work area corner. It is window position,
// not transparent window content, so clicks there reach whatever is below.
constexpr int kMarginRight = 12, kMarginBottom = 10;
constexpr int64_t kReassertMs = 350;      // overlayWindow.ts re-assert after showInactive()

int64_t nowMs() { return static_cast<int64_t>(SDL_GetTicks()); }

// Switches ImGui to `ctx` for the lifetime of the object.
struct ContextScope {
  explicit ContextScope(ImGuiContext* ctx) : prev(ImGui::GetCurrentContext()) { ImGui::SetCurrentContext(ctx); }
  ~ContextScope() { ImGui::SetCurrentContext(prev); }
  ImGuiContext* prev;
};

shiba::platform::NativeWindow nativeOf(SDL_Window* w) {
  const SDL_PropertiesID props = SDL_GetWindowProperties(w);
  if (void* ns = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr))
    return shiba::platform::NativeWindow::fromCocoa(ns);
  if (void* hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))
    return shiba::platform::NativeWindow::fromWin32(hwnd);
  void* display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
  const auto xid = static_cast<uint64_t>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  if (display != nullptr && xid != 0) return shiba::platform::NativeWindow::fromX11(display, xid);
  return {};
}

}  // namespace

void OverlayWindow::setEnabled(bool enabled) {
  if (enabled_ == enabled) return;
  enabled_ = enabled;
  if (!enabled_) destroy();  // TS setOverlayEnabled(false) -> destroyOverlayWindow()
}

void OverlayWindow::setMainFocused(bool focused) { mainFocused_ = focused; }

bool OverlayWindow::interacting() const { return overlay::isInteracting(); }

bool OverlayWindow::ensureCreated() {
  if (window_ != nullptr) return true;
  const SDL_WindowFlags flags = SDL_WINDOW_TRANSPARENT | SDL_WINDOW_BORDERLESS | SDL_WINDOW_NOT_FOCUSABLE |
                                SDL_WINDOW_UTILITY | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  // macOS wraps a non-activating panel (clicking the overlay must not activate
  // the app and bring the main window forward); elsewhere SDL makes the window.
  panel_ = shiba::platform::createOverlayPanel(static_cast<int>(overlay::kWidth), static_cast<int>(overlay::kInitialHeight));
  if (panel_ != nullptr) {
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_COCOA_WINDOW_POINTER, panel_);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Shiba Track Overlay");
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, static_cast<Sint64>(overlay::kWidth));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, static_cast<Sint64>(overlay::kInitialHeight));
    window_ = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (window_ == nullptr) {
      shiba::platform::releaseOverlayPanel(panel_);
      panel_ = nullptr;
    }
  } else {
    window_ = SDL_CreateWindow("Shiba Track Overlay", static_cast<int>(overlay::kWidth),
                               static_cast<int>(overlay::kInitialHeight), flags);
  }
  if (window_ == nullptr) {
    SDL_Log("[overlay] SDL_CreateWindow failed: %s", SDL_GetError());
    return false;
  }
  renderer_ = SDL_CreateRenderer(window_, nullptr);
  if (renderer_ == nullptr) {
    SDL_Log("[overlay] SDL_CreateRenderer failed: %s", SDL_GetError());
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    shiba::platform::releaseOverlayPanel(panel_);
    panel_ = nullptr;
    return false;
  }
  if (!shiba::platform::configureOverlayWindow(nativeOf(window_))) SDL_Log("[overlay] configureOverlayWindow failed");
  ctx_ = overlay::createContext();
  {
    ContextScope scope(ctx_);
    ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer3_Init(renderer_);
  }
  // The window is exactly its cards, so it takes the mouse whenever it shows.
  // (It used to be click-through until a 10 Hz poll saw the pointer on a card,
  // so a quick click went to the window below instead.)
  shiba::platform::setClickThrough(nativeOf(window_), false);
  height_ = 0;
  reposition(static_cast<int>(overlay::kInitialHeight));
  return true;
}

void OverlayWindow::destroy() {
  if (window_ == nullptr) return;
  if (ctx_ != nullptr) {
    {
      ContextScope scope(ctx_);
      ImGui_ImplSDLRenderer3_Shutdown();
      ImGui_ImplSDL3_Shutdown();
    }
    overlay::destroyContext(ctx_);
    ctx_ = nullptr;
  }
  SDL_DestroyRenderer(renderer_);
  SDL_DestroyWindow(window_);
  shiba::platform::releaseOverlayPanel(panel_);
  panel_ = nullptr;
  renderer_ = nullptr;
  window_ = nullptr;
  visible_ = false;
  pendingFrames_ = 0;
  due_ = false;
}

// resizeOverlay(): hug the content, anchored to the primary display's work
// area bottom-right.
void OverlayWindow::reposition(int height) {
  if (window_ == nullptr) return;
  SDL_Rect area{};
  if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &area)) return;
  const int w = static_cast<int>(overlay::kWidth);
  const int h = std::max(1, std::min(height, area.h - kMarginBottom));
  if (h != height_) SDL_SetWindowSize(window_, w, h);
  SDL_SetWindowPosition(window_, area.x + area.w - w - kMarginRight, area.y + area.h - h - kMarginBottom);
  height_ = h;
}

void OverlayWindow::displaysChanged() {
  if (window_ == nullptr) return;
  const int h = height_;
  height_ = 0;
  reposition(h);
}

void OverlayWindow::processEvent(const SDL_Event& ev) {
  if (ctx_ == nullptr) return;
  {
    ContextScope scope(ctx_);
    // A click uses its own position. SDL reports the right one on the button
    // event, but the last motion can be older (the window just appeared under
    // the pointer, or the pointer moved and clicked between two frames), and
    // ImGui would hit-test the press there: on the card instead of the button.
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
      ImGui::GetIO().AddMousePosEvent(ev.button.x, ev.button.y);
    ImGui_ImplSDL3_ProcessEvent(&ev);
  }
  pendingFrames_ = std::max(pendingFrames_, 2);  // hover/active state settles on the second frame
}

// A press whose release never arrived must not keep the overlay up.
void OverlayWindow::dropLostPress() {
  if (!overlay::pressActive()) return;
  if ((SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0) return;
  if (pendingFrames_ > 0) return;  // the release is still being drawn
  overlay::cancelPress();
  if (ctx_ != nullptr) {
    ContextScope scope(ctx_);
    ImGui::GetIO().AddMouseButtonEvent(0, false);
  }
}

void OverlayWindow::apply() {
  if (!enabled_) {
    shiba::ui::quick::setOverlayShowing(false);
    return;
  }
  // Where windows cannot refuse activation, pressing a card focuses the main
  // window: keep the overlay while that interaction lasts.
  const bool shouldShow = (!mainFocused_ || overlay::isInteracting()) && overlay::hasContent();
  if (shouldShow && !visible_) {
    if (!ensureCreated()) return;
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    SDL_ShowWindow(window_);
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "1");
    shiba::platform::showWithoutActivating(nativeOf(window_));
    visible_ = true;
    SDL_Log("[overlay] shown");
    reassertAtMs_ = nowMs() + kReassertMs;
    pendingFrames_ = std::max(pendingFrames_, 1);
  } else if (!shouldShow && visible_) {
    SDL_HideWindow(window_);
    visible_ = false;
    SDL_Log("[overlay] hidden");
    reassertAtMs_ = 0;
    overlay::cancelPress();
    ContextScope scope(ctx_);
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);  // no stale hover next time
  }
  shiba::ui::quick::setOverlayShowing(visible_);
}

int OverlayWindow::timeoutMs() {
  if (!visible_) return -1;
  const int t = overlay::takeRedrawTimeout();
  if (t == 0) due_ = true;
  if (due_ || pendingFrames_ > 0) return 0;
  const int64_t now = nowMs();
  int64_t best = -1;
  const auto consider = [&best](int64_t ms) { best = best < 0 ? std::max<int64_t>(0, ms) : std::min(best, std::max<int64_t>(0, ms)); };
  if (t > 0) consider(t);
  if (reassertAtMs_ != 0) consider(reassertAtMs_ - now);
  if (overlay::isInteracting()) consider(100);  // look again when the press ends
  return static_cast<int>(best);
}

void OverlayWindow::update() {
  dropLostPress();
  apply();
  if (!visible_) return;
  const int64_t now = nowMs();
  if (reassertAtMs_ != 0 && now >= reassertAtMs_) {
    reassertAtMs_ = 0;
    shiba::platform::showWithoutActivating(nativeOf(window_));
  }
  if (overlay::takeRedrawTimeout() == 0) due_ = true;
  if (due_ || pendingFrames_ > 0) {
    due_ = false;
    if (pendingFrames_ > 0) --pendingFrames_;
    render();
  }
}

// One ImGui frame. Renders it unless the content height changed, in which case
// the window is resized and the caller runs another pass at the new size.
bool OverlayWindow::renderPass(bool present, float* contentHeight) {
  ContextScope scope(ctx_);
  overlay::beginFrame();
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGuiIO& io = ImGui::GetIO();
  int lw = 0, lh = 0, pw = 0, ph = 0;
  SDL_GetWindowSize(window_, &lw, &lh);
  SDL_GetWindowSizeInPixels(window_, &pw, &ph);
  // A hidden window reports scale 1 on macOS while its backing store is dense.
  if (lw > 0 && lh > 0) io.DisplayFramebufferScale = ImVec2(static_cast<float>(pw) / lw, static_cast<float>(ph) / lh);
  ImGui::NewFrame();
  const overlay::FrameResult r = overlay::draw();
  ImGui::Render();
  *contentHeight = r.contentHeight;
  const int want = std::max(1, static_cast<int>(std::ceil(r.contentHeight)));
  if (want != height_) {
    reposition(want);
    return false;
  }
  const ImVec2 fb = io.DisplayFramebufferScale;
  SDL_SetRenderScale(renderer_, fb.x, fb.y);
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 0);  // transparent: the desktop shows through
  SDL_RenderClear(renderer_);
  renderImGuiDrawData(ImGui::GetDrawData(), renderer_);
  if (present) SDL_RenderPresent(renderer_);
  overlay::endFrame();
  return true;
}

void OverlayWindow::render() {
  float h = 0;
  for (int pass = 0; pass < 3; ++pass)
    if (renderPass(true, &h)) break;
}

bool OverlayWindow::screenshot(const std::string& path, uint32_t background) {
  enabled_ = true;
  if (!ensureCreated()) return false;
  float h = 0;
  renderPass(false, &h);  // sizes the window to the content
  int pw = 0, ph = 0;
  SDL_GetWindowSizeInPixels(window_, &pw, &ph);
  SDL_Texture* target = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, pw, ph);
  if (target == nullptr || !SDL_SetRenderTarget(renderer_, target)) {
    SDL_Log("[overlay] off-screen target failed: %s", SDL_GetError());
    if (target) SDL_DestroyTexture(target);
    return false;
  }
  // Entrance animations run on the wall clock (0.3-0.4 s): a few spaced frames.
  for (int i = 0; i < 8; ++i) {
    SDL_PumpEvents();
    renderPass(false, &h);
    SDL_Delay(70);
  }
  renderPass(false, &h);
  SDL_Surface* shot = SDL_RenderReadPixels(renderer_, nullptr);
  SDL_SetRenderTarget(renderer_, nullptr);
  SDL_DestroyTexture(target);
  if (shot == nullptr) return false;
  SDL_Surface* rgba = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(shot);
  if (rgba == nullptr) return false;
  // The target holds premultiplied colour (ImGui blends onto transparent black):
  // composite over a stand-in desktop colour so the PNG shows what a user sees.
  const float br = static_cast<float>((background >> 16) & 0xFF), bg = static_cast<float>((background >> 8) & 0xFF),
              bb = static_cast<float>(background & 0xFF);
  std::vector<unsigned char> px(static_cast<size_t>(rgba->w) * rgba->h * 4);
  for (int y = 0; y < rgba->h; ++y) {
    const unsigned char* row = static_cast<unsigned char*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch;
    for (int x = 0; x < rgba->w; ++x) {
      const unsigned char* s = row + x * 4;
      unsigned char* d = px.data() + (static_cast<size_t>(y) * rgba->w + x) * 4;
      const float a = s[3] / 255.0f;
      d[0] = static_cast<unsigned char>(std::min(255.0f, s[0] + br * (1 - a)));
      d[1] = static_cast<unsigned char>(std::min(255.0f, s[1] + bg * (1 - a)));
      d[2] = static_cast<unsigned char>(std::min(255.0f, s[2] + bb * (1 - a)));
      d[3] = 255;
    }
  }
  const bool ok = shiba::ui::writePng(path, rgba->w, rgba->h, px.data());
  SDL_DestroySurface(rgba);
  return ok;
}
