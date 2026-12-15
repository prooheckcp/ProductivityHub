// The menu-bar menu: its rows and what their buttons do. No status item is
// created and the menu is never popped up. SHIBA_TRAY_SHOT=<out.png> also draws
// the rows into an image.
#import <AppKit/AppKit.h>
#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>

#include "shiba/core/events.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/quick_timers.hpp"
#include "tray.hpp"

using namespace shiba;

namespace {

// Buttons of a row, left to right: play/pause, pin.
NSButton* buttonOf(NSMenuItem* item, int index) {
  int n = 0;
  for (NSView* v in item.view.subviews)
    if ([v isKindOfClass:NSButton.class] && n++ == index) return (NSButton*)v;
  return nil;
}

NSMenuItem* rowNamed(NSMenu* menu, NSString* name) {
  for (NSMenuItem* i in menu.itemArray)
    if (i.view != nil && [i.title isEqualToString:name]) return i;
  return nil;
}

void drawRows(NSMenu* menu, const char* path) {
  CGFloat h = 12;
  for (NSMenuItem* i in menu.itemArray) h += i.view ? NSHeight(i.view.frame) : 24;
  NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                                                  pixelsWide:600
                                                                  pixelsHigh:(NSInteger)h * 2
                                                               bitsPerSample:8
                                                             samplesPerPixel:4
                                                                    hasAlpha:YES
                                                                    isPlanar:NO
                                                              colorSpaceName:NSDeviceRGBColorSpace
                                                                 bytesPerRow:0
                                                                bitsPerPixel:0];
  rep.size = NSMakeSize(300, h);
  NSGraphicsContext* ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext = ctx;
  [[NSColor colorWithWhite:0.16 alpha:1] setFill];
  NSRectFill(NSMakeRect(0, 0, 300, h));
  CGFloat y = h - 6;
  for (NSMenuItem* i in menu.itemArray) {
    if (i.view == nil) {
      y -= 24;
      if (!i.separatorItem)
        [i.title drawAtPoint:NSMakePoint(14, y + 5)
              withAttributes:@{NSFontAttributeName : [NSFont menuFontOfSize:i.enabled ? 13 : 11], NSForegroundColorAttributeName : NSColor.whiteColor}];
      continue;
    }
    y -= NSHeight(i.view.frame);
    i.view.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSBitmapImageRep* row = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:600 pixelsHigh:(NSInteger)NSHeight(i.view.frame) * 2 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
    row.size = i.view.bounds.size;
    [i.view cacheDisplayInRect:i.view.bounds toBitmapImageRep:row];
    [row drawInRect:NSMakeRect(0, y, 300, NSHeight(i.view.frame)) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
  }
  [NSGraphicsContext restoreGraphicsState];
  [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(path) atomically:YES];
}

}  // namespace

TEST_CASE("tray menu: active and recent timers, and their controls") {
  [NSApplication sharedApplication];
  const auto dir = std::filesystem::temp_directory_path() /
                   ("shiba-tray-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::create_directories(dir);
  auto ctx = std::make_unique<core::StoreContext>(dir);
  REQUIRE(ctx->open());
  ui::app().stores = ctx.get();
  ui::app().userDataDir = dir.string();
  ui::initIcons(SHIBA_ASSETS_DIR);
  ui::quick::init();
  core::EventBus::instance().publish(core::topics::kIdentityChanged);
  auto& db = *ctx->db();

  int quits = 0, opens = 0;
  std::string openedId;
  const auto sub = core::EventBus::instance().subscribe(
      core::topics::kOverlayOpenTimer, [&](const nlohmann::json& p) { openedId = p.value("id", std::string()); });
  {
    AppTray tray;
    REQUIRE(tray.create("", [&] { ++opens; }, [&] { ++quits; }, false));
    NSMenu* menu = (__bridge NSMenu*)tray.openMenuForTest();
    CHECK([menu.itemArray.firstObject.title isEqualToString:@"No timers yet"]);

    TimerFormInput in;
    in.name = "Deep work";
    const auto work = core::createTimer(db, in);
    in.name = "Reading a rather long book title that needs an ellipsis";
    REQUIRE(core::createTimer(db, in));
    CountdownTimerFormInput tea;
    tea.name = "Tea";
    tea.durationMs = 180000;
    REQUIRE(core::createCountdownTimer(db, tea));

    tray.openMenuForTest();
    NSMenuItem* row = rowNamed(menu, @"Deep work");
    REQUIRE((row != nil));
    CHECK([menu.itemArray.firstObject.title isEqualToString:@"Recent"]);

    // Start, then the menu lists it as active.
    [buttonOf(row, 0) performClick:nil];
    CHECK(core::listTimers(db).front().runningSince.has_value());
    CHECK(core::listOverlayPins(db).size() == 1);
    tray.openMenuForTest();
    CHECK([menu.itemArray.firstObject.title isEqualToString:@"Active"]);
    CHECK([menu.itemArray[1].title isEqualToString:@"Deep work"]);
    [buttonOf(rowNamed(menu, @"Tea"), 1) performClick:nil];
    CHECK(core::listOverlayPins(db).size() == 2);
    tray.openMenuForTest();
    if (const char* shot = std::getenv("SHIBA_TRAY_SHOT")) drawRows(menu, shot);

    [buttonOf(rowNamed(menu, @"Deep work"), 1) performClick:nil];
    CHECK(core::listOverlayPins(db).size() == 1);
    [buttonOf(rowNamed(menu, @"Deep work"), 0) performClick:nil];
    CHECK_FALSE(core::listTimers(db).front().runningSince.has_value());

    tray.openMenuForTest();
    [rowNamed(menu, @"Deep work").view performSelector:@selector(openTimer)];
    CHECK(openedId == work->id);
    [menu performActionForItemAtIndex:menu.numberOfItems - 2];
    CHECK(opens == 1);
    [menu performActionForItemAtIndex:menu.numberOfItems - 1];
    CHECK(quits == 1);
  }
  core::EventBus::instance().unsubscribe(sub);
  ui::app().stores = nullptr;
  ctx.reset();
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}
