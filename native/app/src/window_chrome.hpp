// Native window chrome matching the Electron window (titleBarStyle:
// 'hiddenInset' on macOS: content under a transparent title bar, traffic
// lights inset over the sidebar). No-op where the OS keeps its own frame.
#pragma once

struct SDL_Window;

void applyWindowChrome(SDL_Window* window);
void logWindowChrome(SDL_Window* window);  // SHIBA_SCALE_DEBUG: traffic-light frames
