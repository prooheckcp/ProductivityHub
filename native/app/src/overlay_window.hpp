// Port of src/main/overlayWindow.ts: the floating timer overlay's window. The
// interface inside it is shiba::ui::overlay (ui/src/overlay/).
//
// Window rules from the platform layer: created TRANSPARENT | BORDERLESS |
// NOT_FOCUSABLE | UTILITY | HIDDEN, configured with
// platform::configureOverlayWindow (screen-saver level, all Spaces, no shadow),
// shown with SDL_ShowWindow while
// SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN is "0" followed by
// platform::showWithoutActivating. SDL_SetWindowAlwaysOnTop is never called.
//
// Visibility: shown only while the overlay is enabled in Settings, the main
// window is not focused, and there is something to show. The window is exactly
// as big as its cards, so it takes every click on it and needs no polling.
#pragma once

#include <cstdint>
#include <string>

struct SDL_Window;
struct SDL_Renderer;
struct ImGuiContext;
union SDL_Event;

class OverlayWindow {
 public:
  ~OverlayWindow() { destroy(); }

  // Settings showTimerOverlay. Disabling destroys the window (TS setOverlayEnabled).
  void setEnabled(bool enabled);
  // Whether the main window is on screen and has the keyboard focus. Called on
  // every loop turn with the actual window state, so a missed or ignored focus
  // event cannot leave both the overlay and the in-app corner up.
  void setMainFocused(bool focused);
  // A press on a card, until shortly after its release.
  bool interacting() const;

  bool ownsWindow(SDL_Window* w) const { return w != nullptr && w == window_; }
  void processEvent(const SDL_Event& ev);
  void displaysChanged();

  // Milliseconds until update() has work (0 = now), -1 = nothing scheduled.
  int timeoutMs();
  // Reconciles visibility, renders when due.
  void update();

  // SHIBA_OVERLAY_SCREENSHOT: renders off-screen (the window stays hidden) and
  // writes a PNG composited over `background` (0xRRGGBB). False on failure.
  bool screenshot(const std::string& path, uint32_t background);

  void destroy();

 private:
  bool ensureCreated();
  void apply();
  void render();
  bool renderPass(bool present, float* contentHeight);
  void reposition(int height);
  void dropLostPress();

  SDL_Window* window_ = nullptr;

  void* panel_ = nullptr;  // macOS: the wrapped non-activating NSPanel (retained)
  SDL_Renderer* renderer_ = nullptr;
  ImGuiContext* ctx_ = nullptr;
  bool enabled_ = false;
  bool mainFocused_ = true;
  bool visible_ = false;
  bool due_ = false;
  int pendingFrames_ = 0;
  int height_ = 0;
  int64_t reassertAtMs_ = 0;
};
