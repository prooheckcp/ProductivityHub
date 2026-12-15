// The floating timer overlay's interface: TimerOverlay.tsx, CornerTimers.tsx
// (variant 'overlay': pinned timers only) and useOverlayPins.ts.
//
// The app owns the window (a transparent, borderless, always-on-top window in
// a screen corner the user picks by dragging it) and its renderer; this module owns a second ImGui context with its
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

inline constexpr float kWidth = 288.0f;         // one card; the window has no margin of its own
inline constexpr float kInitialHeight = 58.0f;  // one card

// Subscribes to the data topics (pins, timers, countdowns, achievement unlocks).
// Call once at startup, before the window exists: popups queued while the
// window is hidden still show once it appears.
void init();

ImGuiContext* createContext();
void destroyContext(ImGuiContext* ctx);

void beginFrame();

struct FrameResult {
  float contentHeight = 0.0f;   // the window should be this tall (TimerOverlay's ResizeObserver)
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
// True from a mouse press on the overlay until shortly after its release. The
// app then ignores activation (no main-window raise).
bool isInteracting();
// A press whose release has not arrived, and a way to drop it: a release can get
// lost (the window hides under the pointer), and must not hold the overlay up.
bool pressActive();
void cancelPress();

// Screenshot / debug helpers (SHIBA_OVERLAY_SCREENSHOT): draw every card as
// hovered, and queue an achievement popup without unlocking anything.
void setForceHover(bool on);
// Tests: a card's current opacity (-1 when it has not been drawn).
float cardOpacity(const std::string& key);
void showAchievementPopup(const std::string& achievementId);

}  // namespace shiba::ui::overlay
