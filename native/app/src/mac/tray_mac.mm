// The menu-bar icon and its menu. The menu is filled when it opens and its
// clocks tick on a timer that only lives while it is open.
#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>

#include "../tray.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/quick_timers.hpp"
#include "shiba/ui/theme.hpp"

namespace core = shiba::core;
namespace quick = shiba::ui::quick;

namespace {

constexpr size_t kRecent = 5;
constexpr CGFloat kRowW = 300, kRowH = 44, kCover = 30, kPad = 14;

NSString* str(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }

// The theme's accent, adjusted by the system for neither mode: it is the one
// colour the app and its menu share.
NSColor* accent() {
  const ImU32 c = shiba::ui::tokens().accent;
  return [NSColor colorWithSRGBRed:((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.0
                             green:((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.0
                              blue:((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.0
                             alpha:1.0];
}

// Covers are photos of a few megabytes: keep the small version only.
NSImage* coverImage(const std::string& file) {
  static NSMutableDictionary<NSString*, NSImage*>* cache = [NSMutableDictionary dictionary];
  NSString* path = str(file);
  if (NSImage* hit = cache[path]) return hit;
  NSImage* out = nil;
  if (CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path], nullptr)) {
    NSDictionary* opts = @{
      (id)kCGImageSourceCreateThumbnailFromImageAlways : @YES,
      (id)kCGImageSourceCreateThumbnailWithTransform : @YES,
      (id)kCGImageSourceThumbnailMaxPixelSize : @(kCover * 4),
    };
    if (CGImageRef img = CGImageSourceCreateThumbnailAtIndex(src, 0, (__bridge CFDictionaryRef)opts)) {
      out = [[NSImage alloc] initWithCGImage:img size:NSZeroSize];
      CGImageRelease(img);
    }
    CFRelease(src);
  }
  if (out != nil) cache[path] = out;
  return out;
}

}  // namespace

// ---- Row ----------------------------------------------------------------------------------

@class ShibaTrayMenu;

// An icon button that highlights under the pointer; menus deliver the mouse to
// the views inside them, and the menu stays open after a click.
@interface ShibaTrayButton : NSButton
@property(nonatomic, strong) NSColor* fill;
@property(nonatomic) BOOL hover;
@end

@implementation ShibaTrayButton
- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  for (NSTrackingArea* a in [self.trackingAreas copy])
    if (a.owner == self) [self removeTrackingArea:a];
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
}
- (void)mouseEntered:(NSEvent*)event {
  self.hover = YES;
  self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent*)event {
  self.hover = NO;
  self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty {
  NSBezierPath* shape = [NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:7 yRadius:7];
  if (self.fill != nil) {
    [[self.fill colorWithAlphaComponent:self.fill.alphaComponent * (self.hover ? (self.fill.alphaComponent < 0.5 ? 1.8 : 0.85) : 1.0)] setFill];
    [shape fill];
  } else if (self.hover) {
    [[NSColor.labelColor colorWithAlphaComponent:0.12] setFill];
    [shape fill];
  }
  NSImage* icon = self.image;
  if (icon == nil) return;
  const NSSize s = icon.size;
  const NSRect r = NSMakeRect(round((NSWidth(self.bounds) - s.width) / 2), round((NSHeight(self.bounds) - s.height) / 2), s.width, s.height);
  [icon drawInRect:r fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
}
@end

// The picture, cropped to a rounded square.
@interface ShibaTrayCover : NSView
@property(nonatomic, strong) NSImage* picture;
@end

@implementation ShibaTrayCover
- (void)drawRect:(NSRect)dirty {
  const NSSize s = self.picture.size;
  if (s.width <= 0 || s.height <= 0) return;
  [NSGraphicsContext saveGraphicsState];
  [[NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:7 yRadius:7] addClip];
  const CGFloat k = MAX(NSWidth(self.bounds) / s.width, NSHeight(self.bounds) / s.height);
  const NSRect r = NSMakeRect((NSWidth(self.bounds) - s.width * k) / 2, (NSHeight(self.bounds) - s.height * k) / 2, s.width * k, s.height * k);
  [self.picture drawInRect:r fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
  [NSGraphicsContext restoreGraphicsState];
}
@end

@interface ShibaTrayRow : NSView
- (instancetype)initWithItem:(const quick::Item&)item menu:(ShibaTrayMenu*)menu;
- (void)tick;
@property(nonatomic, strong, readonly) ShibaTrayButton* play;
@property(nonatomic, strong, readonly) ShibaTrayButton* pin;
- (void)openTimer;
@end

@interface ShibaTrayMenu : NSObject <NSMenuDelegate>
@property(nonatomic, strong) NSStatusItem* status;
@property(nonatomic, strong) NSMenu* menu;
@property(nonatomic, strong) NSTimer* clock;
@property(nonatomic, copy) void (^onOpen)(void);
@property(nonatomic, copy) void (^onQuit)(void);
- (void)rebuild;
- (void)rebuildSoon;
@end

@implementation ShibaTrayRow {
  quick::Item _item;
  __weak ShibaTrayMenu* _menu;
  NSTextField* _time;
  BOOL _hover;
}

- (NSImage*)symbol:(NSString*)name size:(CGFloat)size color:(NSColor*)color label:(NSString*)label {
  NSImage* img = [NSImage imageWithSystemSymbolName:name accessibilityDescription:label];
  NSImageSymbolConfiguration* conf = [NSImageSymbolConfiguration configurationWithPointSize:size weight:NSFontWeightSemibold];
  conf = [conf configurationByApplyingConfiguration:[NSImageSymbolConfiguration configurationWithPaletteColors:@[ color ]]];
  return [img imageWithSymbolConfiguration:conf];
}

- (ShibaTrayButton*)button:(NSString*)symbol x:(CGFloat)x fill:(NSColor*)fill tint:(NSColor*)tint label:(NSString*)label action:(SEL)action {
  ShibaTrayButton* b = [[ShibaTrayButton alloc] initWithFrame:NSMakeRect(x, (kRowH - 28) / 2, 28, 28)];
  b.bordered = NO;
  b.title = @"";
  b.fill = fill;
  b.image = [self symbol:symbol size:12 color:tint label:label];
  b.toolTip = label;
  b.accessibilityLabel = [NSString stringWithFormat:@"%@ %@", label, str(_item.name)];
  b.autoresizingMask = NSViewMinXMargin;
  b.target = self;
  b.action = action;
  [self addSubview:b];
  return b;
}

- (NSTextField*)text:(NSString*)s frame:(NSRect)frame font:(NSFont*)font color:(NSColor*)color {
  NSTextField* f = [NSTextField labelWithString:s];
  f.font = font;
  f.textColor = color;
  f.lineBreakMode = NSLineBreakByTruncatingTail;
  f.frame = frame;
  [self addSubview:f];
  return f;
}

- (instancetype)initWithItem:(const quick::Item&)item menu:(ShibaTrayMenu*)menu {
  if ((self = [super initWithFrame:NSMakeRect(0, 0, kRowW, kRowH)]) == nil) return nil;
  _item = item;
  _menu = menu;
  self.autoresizingMask = NSViewWidthSizable;

  ShibaTrayCover* cover = [[ShibaTrayCover alloc] initWithFrame:NSMakeRect(kPad, (kRowH - kCover) / 2, kCover, kCover)];
  cover.picture = coverImage(quick::coverFile(item.imagePath));
  [self addSubview:cover];

  const CGFloat pinX = kRowW - kPad - 28, playX = pinX - 4 - 28;
  const CGFloat textX = kPad + kCover + 10, textW = playX - 8 - textX;
  [self text:str(item.name)
       frame:NSMakeRect(textX, 22, textW, 17)
        font:[NSFont systemFontOfSize:13 weight:NSFontWeightMedium]
       color:NSColor.labelColor];
  CGFloat clockX = textX;
  if (item.running) {
    NSView* dot = [[NSView alloc] initWithFrame:NSMakeRect(textX + 2, 11, 6, 6)];
    dot.wantsLayer = YES;
    dot.layer.cornerRadius = 3;
    dot.layer.backgroundColor = accent().CGColor;
    [self addSubview:dot];
    clockX += 11;
  }
  _time = [self text:[self timeText]
               frame:NSMakeRect(clockX, 6, textW - (clockX - textX), 15)
                font:[NSFont monospacedDigitSystemFontOfSize:11.5 weight:NSFontWeightRegular]
               color:NSColor.secondaryLabelColor];

  // Pause wears the accent (this one is running); start is quiet until hovered.
  _play = [self button:item.running ? @"pause.fill" : @"play.fill"
                     x:playX
                  fill:item.running ? accent() : [NSColor.labelColor colorWithAlphaComponent:0.08]
                  tint:item.running ? NSColor.whiteColor : NSColor.labelColor
                 label:item.running ? @"Pause" : @"Start"
                action:@selector(togglePlay)];
  _pin = [self button:item.pinned ? @"pin.fill" : @"pin"
                    x:pinX
                 fill:nil
                 tint:item.pinned ? accent() : NSColor.secondaryLabelColor
                label:item.pinned ? @"Unpin" : @"Pin"
               action:@selector(togglePin)];

  self.accessibilityElement = YES;
  self.accessibilityRole = NSAccessibilityMenuItemRole;
  self.accessibilityLabel = [NSString stringWithFormat:@"%@, %@", str(item.name), [self timeText]];
  return self;
}

- (NSString*)timeText {
  NSString* clock = str(quick::clockText(_item));
  return _item.isTimer ? clock : [clock stringByAppendingString:@" left"];
}

- (void)tick {
  if (!_item.running) return;
  for (const auto& i : quick::all(core::nowMs()))
    if (i.key == _item.key) _item.ms = i.ms;
  _time.stringValue = [self timeText];
}

- (void)togglePlay {
  quick::togglePlay(_item.key);
  [_menu rebuildSoon];
}

- (void)togglePin {
  quick::setPinned(_item.key, !_item.pinned);
  [_menu rebuildSoon];
}

- (void)openTimer {
  const quick::Item item = _item;
  [_menu.menu cancelTracking];
  quick::openInApp(item);
}

- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  for (NSTrackingArea* a in [self.trackingAreas copy]) [self removeTrackingArea:a];
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
}
- (void)mouseEntered:(NSEvent*)event {
  _hover = YES;
  self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent*)event {
  _hover = NO;
  self.needsDisplay = YES;
}
- (void)mouseUp:(NSEvent*)event {
  // Same rule as the overlay: the strip around the buttons does nothing.
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  if (NSPointInRect(p, self.bounds) && p.x < NSMinX(_play.frame) - 6) [self openTimer];
}
- (void)drawRect:(NSRect)dirty {
  if (!_hover) return;
  [[NSColor.labelColor colorWithAlphaComponent:0.07] setFill];
  [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds, 5, 1) xRadius:8 yRadius:8] fill];
}
@end

// ---- Menu ---------------------------------------------------------------------------------

@implementation ShibaTrayMenu

- (void)addHeader:(NSString*)title {
  if (@available(macOS 14.0, *)) {
    [self.menu addItem:[NSMenuItem sectionHeaderWithTitle:title]];
  } else {
    NSMenuItem* header = [[NSMenuItem alloc] initWithTitle:title action:nil keyEquivalent:@""];
    header.enabled = NO;
    [self.menu addItem:header];
  }
}

- (void)addRows:(const std::vector<quick::Item>&)items {
  for (const auto& i : items) {
    NSMenuItem* row = [[NSMenuItem alloc] initWithTitle:str(i.name) action:nil keyEquivalent:@""];
    row.view = [[ShibaTrayRow alloc] initWithItem:i menu:self];
    [self.menu addItem:row];
  }
}

- (void)rebuild {
  [self.menu removeAllItems];
  const quick::Groups g = quick::groups(core::nowMs(), kRecent);
  if (!g.active.empty()) {
    [self addHeader:@"Active"];
    [self addRows:g.active];
  }
  if (!g.recent.empty()) {
    [self addHeader:@"Recent"];
    [self addRows:g.recent];
  }
  if (g.active.empty() && g.recent.empty()) [self addHeader:@"No timers yet"];
  [self.menu addItem:NSMenuItem.separatorItem];
  NSMenuItem* open = [[NSMenuItem alloc] initWithTitle:@"Open Shiba Track" action:@selector(openApp) keyEquivalent:@""];
  open.target = self;
  [self.menu addItem:open];
  NSMenuItem* quit = [[NSMenuItem alloc] initWithTitle:@"Quit" action:@selector(quitApp) keyEquivalent:@""];
  quit.target = self;
  [self.menu addItem:quit];
}

// After a click inside a row: the row must not disappear while it is still
// handling it. Common modes include menu tracking.
- (void)rebuildSoon {
  __weak ShibaTrayMenu* weak = self;
  CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
    [weak rebuild];
  });
  CFRunLoopWakeUp(CFRunLoopGetMain());
}

- (void)openApp {
  if (self.onOpen) self.onOpen();
}
- (void)quitApp {
  if (self.onQuit) self.onQuit();
}

- (void)menuNeedsUpdate:(NSMenu*)menu {
  [self rebuild];
}
- (void)menuWillOpen:(NSMenu*)menu {
  __weak ShibaTrayMenu* weak = self;
  self.clock = [NSTimer timerWithTimeInterval:1.0
                                      repeats:YES
                                        block:^(NSTimer*) {
                                          for (NSMenuItem* i in weak.menu.itemArray)
                                            if ([i.view isKindOfClass:ShibaTrayRow.class]) [(ShibaTrayRow*)i.view tick];
                                        }];
  [NSRunLoop.mainRunLoop addTimer:self.clock forMode:NSRunLoopCommonModes];
}
- (void)menuDidClose:(NSMenu*)menu {
  [self.clock invalidate];
  self.clock = nil;
}
@end

// ---- AppTray ------------------------------------------------------------------------------

struct AppTray::Impl {
  ShibaTrayMenu* controller = nil;
};

AppTray::AppTray() = default;
AppTray::~AppTray() { destroy(); }

bool AppTray::create(const std::string& iconPath, std::function<void()> onOpen, std::function<void()> onQuit, bool visible) {
  if (impl_) return true;
  impl_ = std::make_unique<Impl>();
  ShibaTrayMenu* c = [[ShibaTrayMenu alloc] init];
  impl_->controller = c;
  c.onOpen = ^{
    if (onOpen) onOpen();
  };
  c.onQuit = ^{
    if (onQuit) onQuit();
  };
  c.menu = [[NSMenu alloc] initWithTitle:@"Shiba Track"];
  c.menu.delegate = c;
  c.menu.autoenablesItems = YES;
  c.menu.minimumWidth = kRowW;
  if (!visible) return true;
  c.status = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
  if (c.status == nil) {
    impl_.reset();
    return false;
  }
  NSImage* icon = [[NSImage alloc] initWithContentsOfFile:str(iconPath)];
  icon.size = NSMakeSize(18, 18);
  c.status.button.image = icon;
  c.status.button.toolTip = @"Shiba Track";
  c.status.button.accessibilityLabel = @"Shiba Track";
  c.status.menu = c.menu;
  return true;
}

void AppTray::destroy() {
  if (!impl_) return;
  ShibaTrayMenu* c = impl_->controller;
  [c.clock invalidate];
  if (c.status != nil) [NSStatusBar.systemStatusBar removeStatusItem:c.status];
  impl_.reset();
}

void* AppTray::openMenuForTest() {
  if (!impl_) return nullptr;
  [impl_->controller menuNeedsUpdate:impl_->controller.menu];
  return (__bridge void*)impl_->controller.menu;
}
