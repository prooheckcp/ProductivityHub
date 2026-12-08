// Process-level activation (Dock presence, bringing the app forward).
#pragma once

namespace shiba::platform {

enum class ActivationPolicy {
  Regular,    // Dock icon and Cmd-Tab entry
  Accessory,  // no Dock icon: hidden to the tray
};

// mac: NSApp setActivationPolicy. No-op elsewhere (the taskbar entry follows
// window visibility). Main thread.
void setActivationPolicy(ActivationPolicy policy);
// mac: the current policy. Regular elsewhere.
ActivationPolicy activationPolicy();
// mac: activateIgnoringOtherApps:YES, the TS win.show() + focus() path. No-op
// elsewhere; use SDL_RaiseWindow (and, on Windows, the second instance calls
// AllowSetForegroundWindow before forwarding, so the primary may raise itself).
void activateApp();

// Runs the main thread's run loop for `seconds` (mac CFRunLoop), so
// notifications and Apple Events are delivered without an SDL event loop:
// headless runs and tests. No-op returning immediately elsewhere.
void runMainRunLoopFor(double seconds);

}  // namespace shiba::platform
