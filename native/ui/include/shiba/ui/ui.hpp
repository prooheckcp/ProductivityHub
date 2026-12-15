// UI module entry points used by the app's main loop.
//
//   ui::init(opts)                 once, after ImGui::CreateContext and the backends
//   per frame:
//     MainQueue::drain()
//     ui::beginFrame()             before ImGui::NewFrame (font rebuilds, navigation)
//     ImGui::NewFrame(); ui::drawFrame(); ImGui::Render(); <render>
//     ui::endFrame()               after rendering (texture bookkeeping)
//   ui::shutdown()                 before ImGui::DestroyContext
#pragma once

#include <string>

#include "shiba/core/models.hpp"

namespace shiba::ui {

struct InitOptions {
  std::string assetsDir;      // folder holding images/ and locales/
  std::string userDataDir;    // SHIBA_USER_DATA_DIR or the platform default
  AppSettings settings;       // initial settings copy
  std::string route = "/";    // initial route
  bool debugPanel = false;    // show the dev panel at start (F12 toggles)
};

bool init(const InitOptions& options);
void beginFrame();
void drawFrame();
void endFrame();
void shutdown();

// Writes RGBA pixels (top row first) to a PNG. False on failure.
bool writePng(const std::string& path, int width, int height, const unsigned char* rgba);

}  // namespace shiba::ui
