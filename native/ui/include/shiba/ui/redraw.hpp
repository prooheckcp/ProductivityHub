// Frame scheduling for the draw-only-when-something-changed loop
// (native/ARCHITECTURE.md section 4). The loop sleeps until input, a wake from
// another thread, or the earliest deadline requested here.
#pragma once

#include <cstdint>
#include <source_location>

namespace shiba::ui {

// Ask for a frame in `ms` milliseconds (0 = as soon as possible). Requests
// merge: the earliest one wins. Use once per second for a visible running
// timer; never request every frame unless something is actually animating.
// SHIBA_REDRAW_DEBUG=1 logs every request with its call site.
void requestRedrawIn(int ms, std::source_location where = std::source_location::current());
inline void requestRedraw(std::source_location where = std::source_location::current()) { requestRedrawIn(0, where); }

// For the app loop: milliseconds until the earliest requested frame (0 when it
// is due), or -1 when nothing is scheduled. Due requests are consumed.
int takeRedrawTimeout();

// The app loop reports mouse and keyboard input of the main window; animations
// slow down, then stop, when nobody has touched the app for a while.
void noteUserInput();
int64_t msSinceUserInput();

}  // namespace shiba::ui
