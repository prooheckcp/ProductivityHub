// Port of src/main/tray.ts on SDL3's SDL_Tray: a menu-bar / notification-area
// icon with "Open Shiba Track", a separator and "Quit". tray.ts also opened the
// window on a plain click; SDL_Tray always opens the menu on click (Windows
// included), which is why "Open Shiba Track" stays the first entry.
// Callbacks run on the main thread, from inside the SDL event pump.
#pragma once

#include <functional>
#include <string>

struct SDL_Tray;
struct SDL_TrayEntry;

class AppTray {
 public:
  ~AppTray() { destroy(); }
  bool create(const std::string& iconPath, std::function<void()> onOpen, std::function<void()> onQuit);
  void destroy();

 private:
  static void openCallback(void* self, SDL_TrayEntry*);
  static void quitCallback(void* self, SDL_TrayEntry*);
  SDL_Tray* tray_ = nullptr;
  std::function<void()> onOpen_;
  std::function<void()> onQuit_;
};
