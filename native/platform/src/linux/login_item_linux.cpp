#include <shiba/platform/login_item.hpp>

#include <cstdlib>
#include <unistd.h>

#include "common/platform_detail.hpp"

namespace shiba::platform {

LoginItemStatus loginItemStatus() {
  return detail::autostartFileEnabled(detail::xdgConfigHome()) ? LoginItemStatus::Enabled
                                                               : LoginItemStatus::Disabled;
}

bool isLoginItemEnabled() { return loginItemStatus() == LoginItemStatus::Enabled; }

bool setLoginItemEnabled(bool enabled) {
  const std::string exe = currentExecutablePath();
  if (enabled && exe.empty()) return false;
  return detail::setAutostartFile(detail::xdgConfigHome(), exe, enabled);
}

void beginLaunchObservation() {}

bool wasLaunchedHidden(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (argv[i] && std::string_view(argv[i]) == kHiddenArg) return true;
  }
  return false;
}

std::string currentExecutablePath() {
  // An AppImage runs from a temporary mount; the stable path is $APPIMAGE.
  if (const char* appImage = std::getenv("APPIMAGE"); appImage && *appImage) return appImage;
  char buf[4096];
  ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  return n > 0 ? std::string(buf, static_cast<size_t>(n)) : std::string();
}

}  // namespace shiba::platform
