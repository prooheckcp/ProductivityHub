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
//
// Placement: it sits in a corner of a screen's work area. Dragging a card moves
// it; on release it glides to the corner nearest to where it was dropped, and
// that corner (and screen) is reported through onPlacementChanged to be saved.
#pragma once

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_rect.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

struct SDL_Window;
struct SDL_Renderer;
struct ImGuiContext;
union SDL_Event;

class OverlayWindow {
 public:
  enum class Corner { TopLeft, TopRight, BottomLeft, BottomRight };
  struct Placement {
    Corner corner = Corner::BottomRight;
    std::string display;  // screen name; "" or an unplugged screen = the main one
    bool operator==(const Placement&) const = default;
  };

  ~OverlayWindow() { destroy(); }

  // The saved placement (settings). Ignored while a drag or glide is running.
  void setPlacement(const Placement& placement);
  const Placement& placement() const { return placement_; }
  // Called once a drop picks a corner, before the glide starts.
  std::function<void(const Placement&)> onPlacementChanged;

  // Pure helpers (tested): the corner nearest a point of `area`, and the window
  // position for that corner.
  static Corner nearestCorner(SDL_FPoint point, const SDL_Rect& area);
  static SDL_Point cornerPosition(Corner corner, const SDL_Rect& area, int w, int h);
  static const char* cornerName(Corner corner);
  static std::optional<Corner> parseCorner(const std::string& name);

  // Where the window was last put (global coordinates).
  SDL_Point position() const { return pos_; }
  bool dragging() const { return dragging_; }
  bool gliding() const { return glideStartMs_ != 0; }
  // Tests: the pointer in global coordinates and the buttons held
  // (default SDL_GetGlobalMouseState).
  std::function<SDL_MouseButtonFlags(float*, float*)> globalMouse;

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
  SDL_MouseButtonFlags pointer(float* x, float* y) const;
  SDL_Rect workArea(SDL_DisplayID* display = nullptr) const;
  void moveTo(SDL_Point p);
  void trackDrag();
  void startDrag();
  void endDrag();
  void stepGlide();
  void checkPointerLeft();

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

  Placement placement_;
  SDL_Point pos_{0, 0};
  bool pressing_ = false;      // left button went down on a card
  bool dragging_ = false;      // ... and moved far enough to be a drag
  SDL_FPoint pressGlobal_{0, 0};
  SDL_Point pressWindow_{0, 0};
  SDL_Point glideFrom_{0, 0};
  int64_t glideStartMs_ = 0;
  // The cards think the pointer is over them (last motion was inside and no
  // leave since). Checked against the real pointer, because a leave event can
  // be lost while the app is in the background.
  bool pointerInside_ = false;
  int64_t hoverCheckAtMs_ = 0;
};
