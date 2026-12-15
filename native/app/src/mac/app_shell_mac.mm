#include "app_shell.hpp"

#import <AppKit/AppKit.h>
#include <objc/runtime.h>

namespace {

std::function<void()> g_onReopen;

BOOL shouldHandleReopen(id, SEL, NSApplication*, BOOL) {
  if (g_onReopen) g_onReopen();
  return YES;
}

}  // namespace

void installReopenHandler(std::function<void()> onReopen) {
  g_onReopen = std::move(onReopen);
  id delegate = [NSApp delegate];
  if (delegate == nil) return;
  SEL sel = @selector(applicationShouldHandleReopen:hasVisibleWindows:);
  Class cls = [delegate class];
  // "c@:@c": BOOL return, self, _cmd, NSApplication*, BOOL.
  if (!class_addMethod(cls, sel, reinterpret_cast<IMP>(shouldHandleReopen), "c@:@c"))
    class_replaceMethod(cls, sel, reinterpret_cast<IMP>(shouldHandleReopen), "c@:@c");
}
