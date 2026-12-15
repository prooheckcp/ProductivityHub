#include "window_chrome.hpp"

#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>

#include <initializer_list>

void applyWindowChrome(SDL_Window* window) {
  NSWindow* ns = (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (ns == nil) return;
  ns.styleMask |= NSWindowStyleMaskFullSizeContentView;
  ns.titlebarAppearsTransparent = YES;
  ns.titleVisibility = NSWindowTitleHidden;
  // hiddenInset, as Electron does it: an empty toolbar (default style) makes
  // the title bar taller, which insets the traffic lights.
  NSToolbar* toolbar = [[NSToolbar alloc] initWithIdentifier:@"shiba-inset"];
  ns.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
  ns.toolbar = toolbar;
  ns.toolbarStyle = NSWindowToolbarStyleUnified;  // 52pt bar: the lights sit inset inside the sidebar panel
  ns.movableByWindowBackground = NO;
}

void logWindowChrome(SDL_Window* window) {
  NSWindow* ns = (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                            SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (ns == nil) return;
  const NSRect content = [ns contentRectForFrameRect:ns.frame];
  for (NSWindowButton b : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton}) {
    NSButton* btn = [ns standardWindowButton:b];
    if (btn == nil) continue;
    const NSRect r = [btn convertRect:btn.bounds toView:nil];  // window coords, origin bottom-left
    SDL_Log("[chrome] button %d: x=%.1f y(top)=%.1f w=%.1f h=%.1f", (int)b, r.origin.x,
            ns.frame.size.height - (r.origin.y + r.size.height), r.size.width, r.size.height);
  }
  NSView* frameView = ns.contentView.superview;
  for (NSPoint q : {NSMakePoint(30, 26), NSMakePoint(200, 20), NSMakePoint(200, 45), NSMakePoint(1180, 30), NSMakePoint(600, 60), NSMakePoint(600, 200)}) {
    const NSPoint inWin = NSMakePoint(q.x, ns.frame.size.height - q.y);
    NSView* hit = [frameView hitTest:[frameView.superview ?: frameView convertPoint:inWin fromView:nil]];
    SDL_Log("[chrome] hit (%.0f,%.0f) -> %s%s", q.x, q.y, hit ? [NSStringFromClass([hit class]) UTF8String] : "nil",
            hit == ns.contentView ? " (content)" : "");
  }
  SDL_Log("[chrome] frame %.0fx%.0f content %.0fx%.0f layout h=%.1f", ns.frame.size.width, ns.frame.size.height,
          content.size.width, content.size.height, ns.contentLayoutRect.size.height);
}
