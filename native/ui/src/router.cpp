#include "shiba/ui/router.hpp"

#include <optional>
#include <unordered_map>

#include "shiba/ui/i18n.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/widgets/page_header.hpp"

namespace shiba::ui {
namespace {

std::unordered_map<std::string, ScreenFn>& registry() {
  static std::unordered_map<std::string, ScreenFn> screens;  // function-local: safe from static-init order
  return screens;
}

Route g_route;
std::optional<std::pair<std::string, nlohmann::json>> g_pending;
bool g_initialised = false;

std::vector<std::string_view> segments(std::string_view path) {
  std::vector<std::string_view> out;
  size_t i = 0;
  while (i < path.size()) {
    while (i < path.size() && path[i] == '/') ++i;
    size_t j = i;
    while (j < path.size() && path[j] != '/') ++j;
    if (j > i) out.push_back(path.substr(i, j - i));
    i = j;
  }
  return out;
}

bool matchRoute(const RouteDef& def, std::string_view path, Route& out) {
  const auto want = segments(def.pattern);
  const auto have = segments(path);
  if (want.size() != have.size()) return false;
  std::map<std::string, std::string> params;
  for (size_t i = 0; i < want.size(); ++i) {
    if (!want[i].empty() && want[i][0] == ':')
      params[std::string(want[i].substr(1))] = std::string(have[i]);
    else if (want[i] != have[i])
      return false;
  }
  out.screen = def.screen;
  out.params = std::move(params);
  return true;
}

Route resolve(const std::string& path, nlohmann::json state) {
  Route r;
  r.path = path.empty() ? "/" : path;
  r.state = std::move(state);
  for (const auto& def : routeTable())
    if (matchRoute(def, r.path, r)) break;
  return r;
}

const RouteDef* routeDefFor(const Route& r) {
  for (const auto& def : routeTable()) {
    Route tmp;
    if (matchRoute(def, r.path, tmp)) return &def;
  }
  return nullptr;
}

}  // namespace

void registerScreen(const std::string& name, ScreenFn fn) { registry()[name] = std::move(fn); }
bool hasScreen(const std::string& name) { return registry().count(name) > 0; }

const std::vector<RouteDef>& routeTable() {
  static const std::vector<RouteDef> table = {
      // NAV_ITEMS
      {"/", "home", "nav.home"},
      {"/todo", "todo", "nav.todo"},
      {"/notes", "notes", "nav.notes"},
      {"/calendar", "calendar", "nav.calendar"},
      {"/clock", "clock", "nav.clock"},
      {"/stats", "stats", "nav.stats"},
      {"/achievements", "achievements", "nav.achievements"},
      {"/leaderboard", "leaderboard", "nav.leaderboards"},
      // SECONDARY_NAV_ITEMS
      {"/settings", "settings", "nav.settings"},
      // EXTRA_ROUTES
      {"/time-tracker", "time-tracker", "nav.timeTracker"},
      {"/todo/:projectId", "project-detail", "nav.todo"},
      {"/stats/:category", "stats", "nav.stats"},
      {"/clock/:view", "clock", "nav.clock"},
      {"/calendar/:view", "calendar", "nav.calendar"},
      {"/leaderboard/:category", "leaderboard", "nav.leaderboards"},
      // Dev only (not in the Electron app): widget gallery for screenshots.
      {"/dev/:what", "dev", "nav.settings"},
  };
  return table;
}

const std::vector<NavItem>& navItems() {
  // Add a new page by appending one entry here — the sidebar reads this list.
  static const std::vector<NavItem> items = {
      {"/", "nav.home", IconId::Home, NavAnim::Bob, {}},
      {"/todo", "nav.todo", IconId::Checklist, NavAnim::Pop, {}},
      {"/notes", "nav.notes", IconId::Note, NavAnim::Tilt, {}},
      {"/calendar", "nav.calendar", IconId::Calendar, NavAnim::Pop,
       {{"/calendar/month", "nav.calendarMonth", IconId::Calendar, NavAnim::Pop},
        {"/calendar/week", "nav.calendarWeek", IconId::Calendar, NavAnim::Pop},
        {"/calendar/day", "nav.calendarDay", IconId::Calendar, NavAnim::Pop},
        {"/calendar/agenda", "nav.calendarSchedule", IconId::Checklist, NavAnim::Tilt}}},
      // Time Tracker leads the group, so clicking the section header lands there.
      {"/clock", "nav.clock", IconId::Alarm, NavAnim::Wobble,
       {{"/time-tracker", "nav.timeTracker", IconId::Timer, NavAnim::Spin},
        {"/clock/alarms", "nav.alarms", IconId::Alarm, NavAnim::Wobble},
        {"/clock/timers", "nav.timers", IconId::Timer, NavAnim::Spin}}},
      {"/stats", "nav.stats", IconId::Chart, NavAnim::Grow,
       {{"/stats/timers", "nav.timers", IconId::Timer, NavAnim::Spin},
        {"/stats/apps", "nav.apps", IconId::Apps, NavAnim::Pop},
        {"/stats/todo", "nav.todo", IconId::Checklist, NavAnim::Pop},
        {"/stats/code", "nav.code", IconId::Code, NavAnim::Tilt}}},
      {"/achievements", "nav.achievements", IconId::Trophy, NavAnim::Swing, {}},
      {"/leaderboard", "nav.leaderboards", IconId::Leaderboard, NavAnim::Grow,
       {{"/leaderboard/code", "nav.code", IconId::Code, NavAnim::Tilt},
        {"/leaderboard/devtools", "nav.devtools", IconId::Settings, NavAnim::Spin},
        {"/leaderboard/games", "nav.games", IconId::Trophy, NavAnim::Swing}}},
  };
  return items;
}

const std::vector<NavItem>& secondaryNavItems() {
  // Pinned to the bottom of the sidebar, separate from the main page list.
  static const std::vector<NavItem> items = {{"/settings", "nav.settings", IconId::Settings, NavAnim::Spin, {}}};
  return items;
}

void navigate(const std::string& path, nlohmann::json state) {
  g_pending = std::make_pair(path, std::move(state));
  requestRedraw();
}

const Route& currentRoute() {
  if (!g_initialised) {
    g_route = resolve("/", nullptr);
    g_initialised = true;
  }
  return g_route;
}

bool isPathActive(std::string_view path, bool end) {
  const auto want = segments(path);
  const auto have = segments(currentRoute().path);
  if (end ? have.size() != want.size() : have.size() < want.size()) return false;
  for (size_t i = 0; i < want.size(); ++i)
    if (want[i] != have[i]) return false;
  return true;
}

void applyPendingNavigation() {
  if (!g_pending) return;
  g_route = resolve(g_pending->first, std::move(g_pending->second));
  g_initialised = true;
  g_pending.reset();
}

void drawCurrentScreen() {
  const Route& r = currentRoute();
  auto it = registry().find(r.screen);
  if (it != registry().end() && it->second) {
    it->second(r);
    return;
  }
  // Placeholder until the screen's port lands (Wave C).
  const RouteDef* def = routeDefFor(r);
  if (def == nullptr) return;  // unknown path: react-router renders nothing in the outlet
  pageHeader(tr(def->titleKey));
}

}  // namespace shiba::ui
