#include "window_chrome.hpp"

#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>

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
  ns.movableByWindowBackground = NO;
}
