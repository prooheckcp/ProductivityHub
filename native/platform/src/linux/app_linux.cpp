#include <shiba/platform/app.hpp>

namespace shiba::platform {

// No Dock on Linux desktops; taskbar entries follow window visibility.
void setActivationPolicy(ActivationPolicy) {}
ActivationPolicy activationPolicy() { return ActivationPolicy::Regular; }
void activateApp() {}
void runMainRunLoopFor(double) {}

}  // namespace shiba::platform
