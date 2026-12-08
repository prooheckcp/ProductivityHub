#include <shiba/platform/login_item.hpp>

#import <AppKit/AppKit.h>
#import <ServiceManagement/ServiceManagement.h>
#include <mach-o/dyld.h>

#include <atomic>
#include <vector>

#include "mac/bundle_mac.hpp"

namespace shiba::platform {

namespace {
std::atomic<bool> gLaunchedAsLoginItem{false};
id gLaunchObserver = nil;
}  // namespace

LoginItemStatus loginItemStatus() {
  if (@available(macOS 13.0, *)) {
    if (!detail::runningFromAppBundle()) return LoginItemStatus::Unsupported;
    switch (SMAppService.mainAppService.status) {
      case SMAppServiceStatusEnabled:
        return LoginItemStatus::Enabled;
      case SMAppServiceStatusRequiresApproval:
        return LoginItemStatus::RequiresApproval;
      case SMAppServiceStatusNotRegistered:
      case SMAppServiceStatusNotFound:
        return LoginItemStatus::Disabled;
    }
    return LoginItemStatus::Disabled;
  }
  // macOS 12: SMAppService does not exist. (The deprecated SMLoginItemSetEnabled
  // needs a helper app; not worth it for the oldest supported release.)
  return LoginItemStatus::Unsupported;
}

bool isLoginItemEnabled() { return loginItemStatus() == LoginItemStatus::Enabled; }

bool setLoginItemEnabled(bool enabled) {
  if (@available(macOS 13.0, *)) {
    if (!detail::runningFromAppBundle()) return false;
    @autoreleasepool {
      SMAppService* service = SMAppService.mainAppService;
      SMAppServiceStatus status = service.status;
      NSError* error = nil;
      if (enabled) {
        if (status == SMAppServiceStatusEnabled || status == SMAppServiceStatusRequiresApproval) return true;
        return [service registerAndReturnError:&error];
      }
      if (status == SMAppServiceStatusNotRegistered || status == SMAppServiceStatusNotFound) return true;
      return [service unregisterAndReturnError:&error];
    }
  }
  return false;
}

void beginLaunchObservation() {
  if (gLaunchObserver) return;
  // applicationDidFinishLaunching is posted while the launch ('oapp') Apple
  // Event is being handled; a login-item launch marks that event with
  // keyAELaunchedAsLogInItem. Same check Chromium/Electron use for
  // wasOpenedAsHidden.
  gLaunchObserver = [[NSNotificationCenter defaultCenter]
      addObserverForName:NSApplicationDidFinishLaunchingNotification
                  object:nil
                   queue:nil
              usingBlock:^(NSNotification*) {
                NSAppleEventDescriptor* event = [[NSAppleEventManager sharedAppleEventManager] currentAppleEvent];
                if (event.eventID == kAEOpenApplication &&
                    [event paramDescriptorForKeyword:keyAEPropData].enumCodeValue == keyAELaunchedAsLogInItem) {
                  gLaunchedAsLoginItem = true;
                }
                [[NSNotificationCenter defaultCenter] removeObserver:gLaunchObserver];
                gLaunchObserver = nil;
              }];
}

bool wasLaunchedHidden(int argc, char** argv) {
  if (gLaunchedAsLoginItem) return true;
  // Also honour the flag, so dev runs can test the hidden start.
  for (int i = 1; i < argc; ++i) {
    if (argv[i] && std::string_view(argv[i]) == kHiddenArg) return true;
  }
  return false;
}

std::string currentExecutablePath() {
  @autoreleasepool {
    NSString* path = [[NSBundle mainBundle] executablePath];
    if (path) return std::string(path.UTF8String);
  }
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buf(size + 1, '\0');
  if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
  return std::string(buf.data());
}

}  // namespace shiba::platform
