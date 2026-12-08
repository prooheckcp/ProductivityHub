#include <shiba/platform/url_scheme.hpp>

#import <AppKit/AppKit.h>

@interface ShibaUrlHandler : NSObject {
 @public
  std::function<void(const std::string&)> onUrl;
}
- (void)handleURLEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)reply;
@end

@implementation ShibaUrlHandler
- (void)handleURLEvent:(NSAppleEventDescriptor*)event withReplyEvent:(NSAppleEventDescriptor*)reply {
  NSString* url = [[event paramDescriptorForKeyword:keyDirectObject] stringValue];
  if (url && onUrl) onUrl(std::string(url.UTF8String ?: ""));
}
@end

namespace shiba::platform {

namespace {
ShibaUrlHandler* gUrlHandler = nil;
}

// The bundle's Info.plist (CFBundleURLTypes) registers the scheme with
// LaunchServices; nothing to do at runtime.
bool registerUrlScheme() { return true; }

bool installDeepLinkHandler(std::function<void(const std::string& url)> onUrl) {
  @autoreleasepool {
    if (!gUrlHandler) gUrlHandler = [[ShibaUrlHandler alloc] init];
    gUrlHandler->onUrl = std::move(onUrl);
    [[NSAppleEventManager sharedAppleEventManager] setEventHandler:gUrlHandler
                                                       andSelector:@selector(handleURLEvent:withReplyEvent:)
                                                     forEventClass:kInternetEventClass
                                                        andEventID:kAEGetURL];
  }
  return true;
}

// LaunchServices keeps a single instance of a bundled app and routes URLs to
// it, so there is no lock to take on macOS.
struct SingleInstance::Impl {};

SingleInstance::SingleInstance() : impl_(std::make_unique<Impl>()) {}
SingleInstance::~SingleInstance() { release(); }

bool SingleInstance::acquire(const std::vector<std::string>&, ArgsHandler, std::string_view) { return true; }
void SingleInstance::release() {}

}  // namespace shiba::platform
