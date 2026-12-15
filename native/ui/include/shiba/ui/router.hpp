// Router: the routes of App.tsx / navigation.tsx, with screens registered by
// name so each screen lives in its own file and never touches this one.
//
//   // native/ui/src/screens/timers_screen.cpp
//   #include "shiba/ui/router.hpp"
//   static void drawTimeTracker(const shiba::ui::Route& route) { ... }
//   SHIBA_SCREEN("time-tracker", drawTimeTracker);
//
// The app links shiba_ui as a whole archive, so a registration in any file of
// the library is kept by the linker.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/ui/icons.hpp"

namespace shiba::ui {

struct Route {
  std::string path;                           // "/stats/apps"
  std::string screen;                         // "stats" (see routeTable())
  std::map<std::string, std::string> params;  // {"category": "apps"} for "/stats/:category"
  nlohmann::json state;                       // react-router location.state, e.g. {"openTimerId": "..."}
};

using ScreenFn = std::function<void(const Route&)>;

// Registers the draw function for a screen name. Drawn inside the content area
// (padding 32px 40px already applied, scrolls vertically).
void registerScreen(const std::string& name, ScreenFn fn);
bool hasScreen(const std::string& name);

struct ScreenRegistrar {
  ScreenRegistrar(const char* name, ScreenFn fn) { registerScreen(name, std::move(fn)); }
};
#define SHIBA_SCREEN_CAT2(a, b) a##b
#define SHIBA_SCREEN_CAT(a, b) SHIBA_SCREEN_CAT2(a, b)
#define SHIBA_SCREEN(name, fn) \
  static const ::shiba::ui::ScreenRegistrar SHIBA_SCREEN_CAT(shibaScreenRegistrar_, __LINE__)(name, fn)

// Every route, in App.tsx order. Screen names: home, todo, project-detail,
// notes, calendar, clock, time-tracker, stats, achievements, leaderboard, settings.
struct RouteDef {
  const char* pattern;   // "/stats/:category"
  const char* screen;
  const char* titleKey;  // translation key for the placeholder title
};
const std::vector<RouteDef>& routeTable();

// Sidebar entries (navigation.tsx NAV_ITEMS / SECONDARY_NAV_ITEMS).
enum class NavAnim { None, Bob, Spin, Wobble, Pop, Tilt, Swing, Grow };
struct NavChild {
  const char* path;
  const char* labelKey;
  IconId icon;
  NavAnim anim;
};
struct NavItem {
  const char* path;
  const char* labelKey;
  IconId icon;
  NavAnim anim;
  std::vector<NavChild> children;
  unsigned rgb = 0x6366F1;       // the icon tile's colour
  const char* section = nullptr;  // locale key: starts a labelled group
};
const std::vector<NavItem>& navItems();

// navigate(path, state): takes effect at the start of the next frame.
void navigate(const std::string& path, nlohmann::json state = nullptr);
const Route& currentRoute();
// NavLink matching: `path` matches the current location or one of its
// descendants (segment-wise); `end` requires an exact match.
bool isPathActive(std::string_view path, bool end = false);

// Applies a pending navigation. Called by the UI root before drawing.
void applyPendingNavigation();
// Draws the current route's screen, or its placeholder when none is registered.
void drawCurrentScreen();

}  // namespace shiba::ui
