#include <shiba/platform/app_icons.hpp>

#include "common/platform_detail.hpp"

namespace shiba::platform {

std::optional<std::vector<std::uint8_t>> appIconPng(const std::string& appPath) {
  auto png = detail::findDesktopIconPng(appPath, detail::xdgDataDirs());
  if (!png) return std::nullopt;
  auto bytes = detail::readFile(*png);
  if (!bytes || bytes->empty()) return std::nullopt;
  return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
}

}  // namespace shiba::platform
