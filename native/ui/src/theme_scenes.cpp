// Placeholder registry; the themes module replaces this with frame pacing.
#include "shiba/ui/theme_scenes.hpp"

#include <map>

#include "shiba/ui/theme.hpp"

namespace shiba::ui {

namespace {
std::map<std::string, ThemeSceneFn>& scenes() {
  static std::map<std::string, ThemeSceneFn> m;
  return m;
}
}  // namespace

void registerThemeScene(const std::string& id, ThemeSceneFn fn) { scenes()[id] = std::move(fn); }
bool hasThemeScene(const std::string& id) { return scenes().count(id) != 0; }

bool drawActiveThemeScene(ImDrawList*, ImVec2, ImVec2) { return false; }

}  // namespace shiba::ui
