#include <shiba/platform/app.hpp>

#import <AppKit/AppKit.h>

#include <chrono>
#include <thread>

namespace shiba::platform {

void setActivationPolicy(ActivationPolicy policy) {
  @autoreleasepool {
    NSApplication* app = [NSApplication sharedApplication];
    [app setActivationPolicy:policy == ActivationPolicy::Regular ? NSApplicationActivationPolicyRegular
                                                                 : NSApplicationActivationPolicyAccessory];
  }
}

ActivationPolicy activationPolicy() {
  @autoreleasepool {
    return [NSApplication sharedApplication].activationPolicy == NSApplicationActivationPolicyRegular
               ? ActivationPolicy::Regular
               : ActivationPolicy::Accessory;
  }
}

void activateApp() {
  @autoreleasepool {
    [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
  }
}

void runMainRunLoopFor(double seconds) {
  NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:seconds];
  while ([deadline timeIntervalSinceNow] > 0) {
    @autoreleasepool {
      // Returns at once when the loop has no sources yet; don't spin then.
      if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, [deadline timeIntervalSinceNow], false) ==
          kCFRunLoopRunFinished) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
      }
    }
  }
}

}  // namespace shiba::platform
