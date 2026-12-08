#include <shiba/platform/overlay.hpp>

#import <AppKit/AppKit.h>

namespace shiba::platform {

namespace {

NSWindow* windowOf(NativeWindow w) {
  if (!w.handle || ![NSThread isMainThread]) return nil;
  id obj = (__bridge id)w.handle;
  return [obj isKindOfClass:[NSWindow class]] ? (NSWindow*)obj : nil;
}

}  // namespace

bool configureOverlayWindow(NativeWindow w) {
  NSWindow* window = windowOf(w);
  if (!window) return false;
  // TS setAlwaysOnTop(true, 'screen-saver'); Electron maps that level to
  // NSScreenSaverWindowLevel, which stays above full-screen apps.
  window.level = NSScreenSaverWindowLevel;
  // setVisibleOnAllWorkspaces(true, {visibleOnFullScreen: true}). A plain
  // NSWindow never changes the activation policy, so Electron's
  // skipTransformProcessType concern does not apply.
  window.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                              NSWindowCollectionBehaviorFullScreenAuxiliary |
                              NSWindowCollectionBehaviorStationary | NSWindowCollectionBehaviorIgnoresCycle;
  window.opaque = NO;
  window.backgroundColor = [NSColor clearColor];
  window.hasShadow = NO;
  window.hidesOnDeactivate = NO;
  window.excludedFromWindowsMenu = YES;
  window.ignoresMouseEvents = YES;  // click-through by default, as in TS build()
  return true;
}

bool setClickThrough(NativeWindow w, bool clickThrough) {
  NSWindow* window = windowOf(w);
  if (!window) return false;
  window.ignoresMouseEvents = clickThrough ? YES : NO;
  return true;
}

bool showWithoutActivating(NativeWindow w) {
  NSWindow* window = windowOf(w);
  if (!window) return false;
  // Only re-orders a window SDL already shows; never shows a hidden one, so
  // SDL's visibility tracking stays right.
  if (!window.visible) return false;
  [window orderFrontRegardless];
  return true;
}

}  // namespace shiba::platform
