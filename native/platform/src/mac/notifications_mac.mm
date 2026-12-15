#include <shiba/platform/notifications.hpp>

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

#include <mutex>

#include "mac/bundle_mac.hpp"

namespace {

std::mutex gHandlerMutex;
shiba::platform::NotificationClickHandler gHandler;
NSString* const kActionKey = @"shibaAction";

}  // namespace

@interface ShibaNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation ShibaNotificationDelegate

// Electron shows notifications while the app is focused too; without this
// delegate method macOS hides them when the app is frontmost.
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler {
  completionHandler(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList |
                    UNNotificationPresentationOptionSound);
}

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
    didReceiveNotificationResponse:(UNNotificationResponse*)response
             withCompletionHandler:(void (^)(void))completionHandler {
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier]) {
    id action = response.notification.request.content.userInfo[kActionKey];
    if ([action isKindOfClass:[NSString class]]) {
      shiba::platform::NotificationClickHandler handler;
      {
        std::lock_guard<std::mutex> lock(gHandlerMutex);
        handler = gHandler;
      }
      if (handler) handler(std::string([(NSString*)action UTF8String] ?: ""));
    }
  }
  completionHandler();
}

@end

namespace shiba::platform {

namespace {

ShibaNotificationDelegate* gDelegate = nil;
std::once_flag gSetupOnce;

// Delegate + one authorization request. Only when bundled: touching
// UNUserNotificationCenter from a bare binary raises an Objective-C exception.
void setupCenter() {
  std::call_once(gSetupOnce, [] {
    @autoreleasepool {
      UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
      gDelegate = [[ShibaNotificationDelegate alloc] init];
      center.delegate = gDelegate;
      [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                            completionHandler:^(BOOL, NSError*){
                            }];
    }
  });
}

}  // namespace

bool notificationsSupported() { return detail::runningFromAppBundle(); }

void initNotifications(NotificationClickHandler onClick) {
  {
    std::lock_guard<std::mutex> lock(gHandlerMutex);
    gHandler = std::move(onClick);
  }
  if (notificationsSupported()) setupCenter();
}

bool notify(const std::string& title, const std::string& body, const std::optional<std::string>& actionId) {
  if (!notificationsSupported()) return false;
  setupCenter();
  @autoreleasepool {
    UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
    content.title = [NSString stringWithUTF8String:title.c_str()] ?: @"";
    content.body = [NSString stringWithUTF8String:body.c_str()] ?: @"";
    content.sound = [UNNotificationSound defaultSound];  // Electron's default (silent: false)
    if (actionId) {
      NSString* action = [NSString stringWithUTF8String:actionId->c_str()];
      if (action) content.userInfo = @{kActionKey : action};
    }
    UNNotificationRequest* request =
        [UNNotificationRequest requestWithIdentifier:[[NSUUID UUID] UUIDString] content:content trigger:nil];
    [[UNUserNotificationCenter currentNotificationCenter] addNotificationRequest:request
                                                           withCompletionHandler:^(NSError*){
                                                           }];
  }
  return true;
}

void shutdownNotifications() {}

}  // namespace shiba::platform
