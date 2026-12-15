#include <shiba/platform/overlay.hpp>

#import <AppKit/AppKit.h>

// The overlay panel's content view: takes the first click (the app is usually
// inactive while the overlay is used) and reports enter/exit/move so SDL tracks
// mouse focus. Unhandled mouse events travel up the responder chain to SDL's
// window listener, as they do from SDL's own view.
@interface ShibaOverlayView : NSView
@end

@implementation ShibaOverlayView
- (BOOL)acceptsFirstMouse:(NSEvent*)event {
  return YES;
}
- (BOOL)isOpaque {
  return NO;
}
- (void)updateTrackingAreas {
  for (NSTrackingArea* area in [self.trackingAreas copy]) [self removeTrackingArea:area];
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                         NSTrackingActiveAlways | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
  [super updateTrackingAreas];
}
@end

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

void* createOverlayPanel(int width, int height) {
  if (![NSThread isMainThread]) return nullptr;
  const NSRect rect = NSMakeRect(0, 0, width, height);
  NSPanel* panel = [[NSPanel alloc] initWithContentRect:rect
                                              styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
  panel.floatingPanel = YES;
  panel.becomesKeyOnlyIfNeeded = YES;
  panel.hidesOnDeactivate = NO;
  panel.releasedWhenClosed = NO;
  panel.opaque = NO;
  panel.backgroundColor = [NSColor clearColor];
  panel.hasShadow = NO;
  panel.acceptsMouseMovedEvents = YES;
  panel.colorSpace = [NSColorSpace sRGBColorSpace];
  ShibaOverlayView* view = [[ShibaOverlayView alloc] initWithFrame:rect];
  view.wantsLayer = YES;
  panel.contentView = view;
  return (void*)CFBridgingRetain(panel);
}

void releaseOverlayPanel(void* panel) {
  if (panel == nullptr) return;
  NSPanel* p = (NSPanel*)CFBridgingRelease(panel);
  [p orderOut:nil];
}

}  // namespace shiba::platform
