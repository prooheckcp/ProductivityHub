// Foreground-app detection, event driven (no polling of a subprocess).
// Port of the detection half of src/main/appTracker.ts. Session bookkeeping
// (finalize, checkpoint every 60 s, min 1 s) is core's tracker, not this file.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace shiba::platform {

struct ForegroundApp {
  // What the TS tracker stored as appName:
  //  mac: the System Events process name, which is the executable name
  //       (e.g. "Code" for Visual Studio Code, "RobloxPlayer"), ".app" stripped.
  //  win: Get-Process ProcessName, the exe file name without ".exe".
  //  linux: /proc/<pid>/comm (the Electron app tracked nothing on Linux).
  std::string name;
  // appPath: mac bundle path without trailing slash ("/Applications/Safari.app"),
  // win full image path, linux /proc/<pid>/exe target. Empty when unknown
  // (TS stored null).
  std::string path;

  bool operator==(const ForegroundApp&) const = default;
};

class ForegroundWatcher {
 public:
  // nullopt means "no foreground app could be determined" (the TS poll's null,
  // which finalizes the running session).
  using Callback = std::function<void(const std::optional<ForegroundApp>&)>;

  ForegroundWatcher();
  ~ForegroundWatcher();
  ForegroundWatcher(const ForegroundWatcher&) = delete;
  ForegroundWatcher& operator=(const ForegroundWatcher&) = delete;

  // Starts watching. The callback runs on a background thread (never the
  // caller's), once right away with the current app and then whenever it
  // changes. Calls are serialised. Returns false when detection is unsupported
  // here (Wayland without X11, no display, Linux built without X11).
  //
  // macOS: activation notifications are delivered through the main run loop,
  // so the main thread must be pumping it (SDL's event loop does; headless code
  // can use shiba::platform::runMainRunLoopFor()).
  bool start(Callback callback);
  // Stops and joins. No callback runs after stop() returns. Safe to call twice.
  void stop();
  bool running() const;
  // The last reported value (thread safe).
  std::optional<ForegroundApp> current() const;

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

// One-shot query of the current foreground app, without a watcher.
std::optional<ForegroundApp> queryForegroundApp();

// Seconds since the last keyboard or mouse input, system wide. 0 when unknown.
double idleSeconds();

}  // namespace shiba::platform
