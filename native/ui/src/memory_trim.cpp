#include "shiba/ui/memory_trim.hpp"

#include <vector>

#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

std::vector<std::function<void()>>& hooks() {
  static std::vector<std::function<void()>> v;
  return v;
}

}  // namespace

void onMemoryTrim(std::function<void()> drop) { hooks().push_back(std::move(drop)); }

void trimMemory() {
  for (const auto& drop : hooks()) drop();
  scene::releaseOwnedTextures();
}

}  // namespace shiba::ui
