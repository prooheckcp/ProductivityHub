#include <shiba/platform/app.hpp>

namespace shiba::platform {

// Windows has no Dock: the taskbar button follows window visibility, and a
// window hidden to the tray already has none.
void setActivationPolicy(ActivationPolicy) {}
ActivationPolicy activationPolicy() { return ActivationPolicy::Regular; }
void activateApp() {}
void runMainRunLoopFor(double) {}

}  // namespace shiba::platform
