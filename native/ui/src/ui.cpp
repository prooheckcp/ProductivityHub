#include "shiba/ui/ui.hpp"

#include <imgui.h>
#include <stb_image_write.h>

#include "debug_panel.hpp"
#include "themes/common/scene_kit.hpp"
#include "widgets/modal_internal.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/widgets/toasts.hpp"

namespace shiba::ui {

bool init(const InitOptions& o) {
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigWindowsMoveFromTitleBarOnly = true;
  AppContext& ctx = app();
  ctx.userDataDir = o.userDataDir;
  initIcons(o.assetsDir);
  const bool localesOk = initI18n(o.assetsDir);
  ctx.loadSettings(o.settings);  // theme tokens + ImGui style + language
  const bool fontsOk = initFonts(o.settings.font, ctx.language());
  initToasts();
  navigate(o.route);
  applyPendingNavigation();
  setDebugPanelVisible(o.debugPanel);
  return localesOk && fontsOk;
}

void beginFrame() {
  updateFonts();
  applyPendingNavigation();
}

void drawFrame() {
  closeStaleModals();
  if (!(app().drawGate && app().drawGate())) drawAppLayout();
  drawDebugPanel();
  // The text cursor blinks (0.8s on / 0.4s off): keep frames coming only while typing.
  if (ImGui::GetIO().WantTextInput) requestRedrawIn(400);
}

void endFrame() {
  collectTextures();
  scene::pumpTextures();
}

void shutdown() {
  shutdownIcons();
  shutdownFonts();
}

bool writePng(const std::string& path, int width, int height, const unsigned char* rgba) {
  return stbi_write_png(path.c_str(), width, height, 4, rgba, width * 4) != 0;
}

}  // namespace shiba::ui
