// Native window flags for the timer overlay (port of src/main/overlayWindow.ts)
// and the handle type platform functions take instead of an SDL_Window.
#pragma once

#include <cstdint>

namespace shiba::platform {

// A native window handle, taken from SDL3 window properties by the app:
//  mac:   SDL_PROP_WINDOW_COCOA_WINDOW_POINTER         -> fromCocoa
//  win:   SDL_PROP_WINDOW_WIN32_HWND_POINTER           -> fromWin32
//  linux: SDL_PROP_WINDOW_X11_DISPLAY_POINTER and
//         SDL_PROP_WINDOW_X11_WINDOW_NUMBER            -> fromX11
struct NativeWindow {
  void* handle = nullptr;        // NSWindow* or HWND
  void* x11Display = nullptr;    // Display*
  std::uint64_t x11Window = 0;   // Window (XID)

  static NativeWindow fromCocoa(void* nsWindow) { return {nsWindow, nullptr, 0}; }
  static NativeWindow fromWin32(void* hwnd) { return {hwnd, nullptr, 0}; }
  static NativeWindow fromX11(void* display, std::uint64_t window) {
    return {nullptr, display, window};
  }
  bool valid() const { return handle != nullptr || (x11Display != nullptr && x11Window != 0); }
};

// Applies the overlay flags once, after creating the window:
// always on top (TS 'screen-saver' level), visible on every Space and over
// full-screen apps, transparent background, no shadow, not in the taskbar or
// window cycling, click-through on (the TS default). Create the SDL window with
// SDL_WINDOW_TRANSPARENT | SDL_WINDOW_BORDERLESS | SDL_WINDOW_NOT_FOCUSABLE |
// SDL_WINDOW_UTILITY | SDL_WINDOW_HIDDEN, and don't call
// SDL_SetWindowAlwaysOnTop afterwards (SDL would reset the level).
bool configureOverlayWindow(NativeWindow window);

// TS setOverlayIgnoreMouse(ignore). While click-through is on, the window gets
// no mouse events at all (there is no "forward" mode as in Electron), so the
// app decides when to turn it off by checking SDL_GetGlobalMouseState against
// the card rects while the overlay is visible.
bool setClickThrough(NativeWindow window, bool clickThrough);

// TS showInactive(). Show the window with SDL_ShowWindow while
// SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN is "0" (SDL must keep tracking
// visibility, so the platform layer never maps the window itself), then call
// this to bring it to the front of its level without activating the app. Also
// what the TS 350 ms re-assert does. Hiding goes through SDL_HideWindow.
bool showWithoutActivating(NativeWindow window);

// macOS: a hidden, borderless, non-activating NSPanel for SDL to wrap
// (SDL_PROP_WINDOW_CREATE_COCOA_WINDOW_POINTER). Clicking it never activates
// the app (which would bring the main window forward), and its view takes the
// first click. Returned retained: call releaseOverlayPanel after the SDL window
// is destroyed. nullptr on other platforms (SDL creates the window itself).
void* createOverlayPanel(int width, int height);
void releaseOverlayPanel(void* panel);

}  // namespace shiba::platform
