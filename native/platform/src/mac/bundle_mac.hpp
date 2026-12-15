// Whether this process runs from an .app bundle. UNUserNotificationCenter and
// SMAppService throw or fail without one (unit tests, bare dev binaries).
#pragma once

#import <Foundation/Foundation.h>

namespace shiba::platform::detail {

inline bool runningFromAppBundle() {
  NSBundle* main = [NSBundle mainBundle];
  return main.bundleIdentifier.length > 0 && [main.bundlePath hasSuffix:@".app"];
}

}  // namespace shiba::platform::detail
