// The floating timer overlay's interface: TimerOverlay.tsx, CornerTimers.tsx
// (variant 'overlay': pinned timers only) and useOverlayPins.ts.
//
// The app owns the window (overlayWindow.ts: a transparent, borderless,
// click-through, always-on-top window in the primary display's bottom-right
// corner) and its renderer; this module owns a second ImGui context with its
// own font atlas and textures, because the main context's textures live on the
// main window's renderer.
//
//   ctx = overlay::createContext();          // then init the SDL3 backends on it
//   per frame, with ctx current:
//     overlay::beginFrame();                 // before the backends' NewFrame
//     ImGui::NewFrame(); r = overlay::draw(); ImGui::Render(); <render>
//     overlay::endFrame();                   // after rendering
//   overlay::destroyContext(ctx);            // after shutting the backends down
//
// Like the main window, the overlay draws only when something changed: data
// events, input, hover transitions, and once per second while a pinned timer
// is running (takeRedrawTimeout).
#pragma once

#include <imgui.h>

#include <string>
#include <vector>

namespace shiba::ui::overlay {

inline constexpr float kWidth = 312.0f;          // overlayWindow.ts WIDTH
inline constexpr float kInitialHeight = 120.0f;  // overlayWindow.ts HEIGHT

// Subscribes to the data topics (pins, timers, countdowns, achievement unlocks).
// Call once at startup, before the window exists: popups queued while the
// window is hidden still show once it appears.
void init();

ImGuiContext* createContext();
void destroyContext(ImGuiContext* ctx);

void beginFrame();

struct HitRect {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // window points
  bool contains(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

struct FrameResult {
  float contentHeight = 0.0f;   // the window should be this tall (TimerOverlay's ResizeObserver)
  std::vector<HitRect> hitRects; // cards and achievement popups: where click-through turns off
};
FrameResult draw();
void endFrame();

// UI thread. True when there is anything to show (pinned timers or an
// achievement popup); the app keeps the window hidden otherwise.
bool hasContent();
// Milliseconds until the overlay wants its next frame (0 = due now), -1 when
// nothing is scheduled. Due requests are consumed. UI thread.
int takeRedrawTimeout();
// Any thread.
void requestRedrawIn(int ms);
// The last hit rects drawn (window points), for the app's click-through poll.
const std::vector<HitRect>& lastHitRects();
// TS overlayInteracting: true from a mouse press on the overlay until 600 ms
// after its release. The app then ignores activation (no main-window raise).
bool isInteracting();

// Screenshot / debug helpers (SHIBA_OVERLAY_SCREENSHOT): draw every card as
// hovered, and queue an achievement popup without unlocking anything.
void setForceHover(bool on);
void showAchievementPopup(const std::string& achievementId);

}  // namespace shiba::ui::overlay
