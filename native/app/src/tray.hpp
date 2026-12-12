// The menu-bar / notification-area icon (port of src/main/tray.ts). Its menu
// lists the running timers and the most recently used ones, each with start or
// pause, pin and open, then "Open Shiba Track" and "Quit".
//
// macOS (mac/tray_mac.mm): an NSStatusItem whose menu is built when it opens,
// with a cover, a live clock and buttons per row. Nothing runs while it is shut.
// Elsewhere (tray.cpp): SDL_Tray, one submenu per timer, rebuilt on data events.
//
// Callbacks run on the main thread, from inside the SDL event pump.
#pragma once

#include <functional>
#include <memory>
#include <string>

class AppTray {
 public:
  AppTray();
  ~AppTray();
  // `visible` false builds everything but the icon (tests).
  bool create(const std::string& iconPath, std::function<void()> onOpen, std::function<void()> onQuit, bool visible = true);
  void destroy();
  // macOS: the NSMenu, filled as if it were opening now. nullptr elsewhere.
  void* openMenuForTest();

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};
