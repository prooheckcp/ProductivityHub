// Overlay flags and activation policy on a real (never shown) NSWindow.
#include <doctest/doctest.h>

#import <AppKit/AppKit.h>

#include <shiba/platform/app.hpp>
#include <shiba/platform/overlay.hpp>

using namespace shiba::platform;

TEST_CASE("overlay flags on an off-screen NSWindow") {
  @autoreleasepool {
    [NSApplication sharedApplication];
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(-10000, -10000, 312, 120)
                                                   styleMask:NSWindowStyleMaskBorderless
                                                     backing:NSBackingStoreBuffered
                                                       defer:YES];
    window.releasedWhenClosed = NO;
    NativeWindow w = NativeWindow::fromCocoa((__bridge void*)window);
    REQUIRE(configureOverlayWindow(w));
    CHECK(window.level == NSScreenSaverWindowLevel);
    CHECK((window.collectionBehavior & NSWindowCollectionBehaviorCanJoinAllSpaces) != 0);
    CHECK((window.collectionBehavior & NSWindowCollectionBehaviorFullScreenAuxiliary) != 0);
    CHECK_FALSE(window.opaque);
    CHECK_FALSE(window.hasShadow);
    CHECK(window.ignoresMouseEvents);
    CHECK(setClickThrough(w, false));
    CHECK_FALSE(window.ignoresMouseEvents);
    CHECK(setClickThrough(w, true));
    CHECK(window.ignoresMouseEvents);
    // Never shows a window SDL considers hidden.
    CHECK_FALSE(showWithoutActivating(w));
    CHECK_FALSE(window.visible);
    [window close];
  }
}

TEST_CASE("activation policy switches between regular and accessory") {
  ActivationPolicy before = activationPolicy();
  setActivationPolicy(ActivationPolicy::Accessory);
  CHECK(activationPolicy() == ActivationPolicy::Accessory);
  setActivationPolicy(ActivationPolicy::Regular);
  CHECK(activationPolicy() == ActivationPolicy::Regular);
  setActivationPolicy(before);
}
