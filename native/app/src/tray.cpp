#include "tray.hpp"

#include <SDL3/SDL.h>

bool AppTray::create(const std::string& iconPath, std::function<void()> onOpen, std::function<void()> onQuit) {
  if (tray_ != nullptr) return true;
  onOpen_ = std::move(onOpen);
  onQuit_ = std::move(onQuit);
  // tray.ts: the app icon resized to 16x16. SDL scales the image to the menu
  // bar's 22 pt on macOS, so the asset is 44 px for Retina.
  SDL_Surface* icon = SDL_LoadPNG(iconPath.c_str());
  if (icon == nullptr) SDL_Log("[tray] icon %s: %s", iconPath.c_str(), SDL_GetError());
  tray_ = SDL_CreateTray(icon, "Shiba Track");
  if (icon) SDL_DestroySurface(icon);
  if (tray_ == nullptr) {
    SDL_Log("[tray] SDL_CreateTray failed: %s", SDL_GetError());
    return false;
  }
  SDL_TrayMenu* menu = SDL_CreateTrayMenu(tray_);
  SDL_TrayEntry* open = SDL_InsertTrayEntryAt(menu, -1, "Open Shiba Track", SDL_TRAYENTRY_BUTTON);
  SDL_SetTrayEntryCallback(open, &AppTray::openCallback, this);
  SDL_InsertTrayEntryAt(menu, -1, nullptr, SDL_TRAYENTRY_BUTTON);  // separator
  SDL_TrayEntry* quit = SDL_InsertTrayEntryAt(menu, -1, "Quit", SDL_TRAYENTRY_BUTTON);
  SDL_SetTrayEntryCallback(quit, &AppTray::quitCallback, this);
  return true;
}

void AppTray::destroy() {
  if (tray_ == nullptr) return;
  SDL_DestroyTray(tray_);
  tray_ = nullptr;
}

void AppTray::openCallback(void* self, SDL_TrayEntry*) {
  auto* t = static_cast<AppTray*>(self);
  if (t->onOpen_) t->onOpen_();
}

void AppTray::quitCallback(void* self, SDL_TrayEntry*) {
  auto* t = static_cast<AppTray*>(self);
  if (t->onQuit_) t->onQuit_();
}
