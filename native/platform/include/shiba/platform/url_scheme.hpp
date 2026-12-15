// shibatrack:// deep links (the OAuth callback) and single-instance forwarding.
// Port of src/main/authProtocol.ts and the requestSingleInstanceLock /
// second-instance wiring in src/main/index.ts.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shiba::platform {

inline constexpr std::string_view kUrlScheme = "shibatrack";

// TS handleDeepLinkUrl's guard: true for "shibatrack://...".
bool isDeepLink(std::string_view url);
// The first argument that is a deep link (Windows and Linux pass the URL on the
// command line), or nullopt.
std::optional<std::string> findDeepLink(const std::vector<std::string>& args);

// Makes this executable the handler for shibatrack://.
//  mac: no-op returning true; the bundle's Info.plist declares CFBundleURLTypes.
//  win: HKCU\Software\Classes\shibatrack, open command "\"<exe>\" \"%1\"".
//  linux: $XDG_DATA_HOME/applications/shibatrack-handler.desktop with
//       MimeType=x-scheme-handler/shibatrack, set as default in
//       $XDG_CONFIG_HOME/mimeapps.list.
bool registerUrlScheme();

// mac only: installs a kAEGetURL Apple Event handler that calls `onUrl` (main
// thread). SDL already installs one that turns the URL into an
// SDL_EVENT_DROP_FILE whose data is the URL string, so the app normally does
// not need this; calling it after SDL_Init replaces SDL's handler. Returns
// false on other systems.
bool installDeepLinkHandler(std::function<void(const std::string& url)> onUrl);

// Single-instance lock. On Windows (named pipe) and Linux (Unix socket in
// $XDG_RUNTIME_DIR), the first process becomes primary and receives the argv of
// later launches; later launches forward their argv and should exit. On macOS
// LaunchServices keeps one instance, so acquire() always succeeds and nothing
// is forwarded.
class SingleInstance {
 public:
  // Runs on a background thread in the primary.
  using ArgsHandler = std::function<void(const std::vector<std::string>& args)>;

  SingleInstance();
  ~SingleInstance();
  SingleInstance(const SingleInstance&) = delete;
  SingleInstance& operator=(const SingleInstance&) = delete;

  // Returns true when this process is the primary instance. Returns false when
  // another instance holds the lock; `args` were forwarded to it (the TS
  // `app.quit()` branch). `name` is only for tests; it must be short.
  bool acquire(const std::vector<std::string>& args, ArgsHandler onSecondInstance,
               std::string_view name = "com.shibatracker.app");
  // Releases the lock and stops the listener. Called by the destructor.
  void release();

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

// Convenience wrapper: SingleInstance for the whole process lifetime.
bool singleInstanceAcquire(const std::vector<std::string>& args,
                           SingleInstance::ArgsHandler onSecondInstanceArgs);

}  // namespace shiba::platform
