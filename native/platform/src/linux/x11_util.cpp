#if defined(SHIBA_HAVE_LINUX_DEPS)

#include "linux/x11_util.hpp"

#include <algorithm>
#include <mutex>

namespace shiba::platform::detail {

namespace {

std::mutex gTrapMutex;
std::vector<Display*> gTrapped;
XErrorHandler gPrevious = nullptr;
bool gInstalled = false;

int trapHandler(Display* d, XErrorEvent* e) {
  XErrorHandler previous = nullptr;
  {
    std::lock_guard<std::mutex> lock(gTrapMutex);
    if (std::find(gTrapped.begin(), gTrapped.end(), d) != gTrapped.end()) return 0;
    previous = gPrevious;
  }
  return previous ? previous(d, e) : 0;
}

}  // namespace

void X11ErrorTrap::install(Display* ours) {
  std::lock_guard<std::mutex> lock(gTrapMutex);
  gTrapped.push_back(ours);
  if (!gInstalled) {
    gPrevious = XSetErrorHandler(trapHandler);
    gInstalled = true;
  }
}

void X11ErrorTrap::uninstall(Display* ours) {
  std::lock_guard<std::mutex> lock(gTrapMutex);
  gTrapped.erase(std::remove(gTrapped.begin(), gTrapped.end(), ours), gTrapped.end());
  // The handler stays installed (it forwards to the previous one): restoring
  // it could clobber a handler installed after ours.
}

}  // namespace shiba::platform::detail

#endif
