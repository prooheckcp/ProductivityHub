#include "shiba/ui/quick_timers.hpp"

#include <algorithm>
#include <atomic>
#include <set>

#include "screens/timers/timer_images.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/overlay.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::quick {
namespace {

std::atomic<bool> g_dirty{true};
bool g_subscribed = false;
bool g_overlayShowing = false;
std::vector<Timer> g_timers;
std::vector<CountdownTimer> g_countdowns;
std::set<std::string> g_pins;

void redrawEverywhere() {
  requestRedraw();
  overlay::requestRedrawIn(0);
}

void refresh() {
  init();
  if (!g_dirty.exchange(false)) return;
  auto db = app().db();
  if (!db) {
    g_timers.clear();
    g_countdowns.clear();
    g_pins.clear();
    return;
  }
  g_timers = core::listTimers(*db);
  g_countdowns = core::listCountdownTimers(*db);
  const auto pins = core::listOverlayPins(*db);
  g_pins = std::set<std::string>(pins.begin(), pins.end());
}

}  // namespace

void init() {
  if (g_subscribed) return;
  g_subscribed = true;
  auto& bus = core::EventBus::instance();
  for (const char* topic : {core::topics::kTimersChanged, core::topics::kClockChanged,
                            core::topics::kOverlayPinsChanged, core::topics::kIdentityChanged})
    bus.subscribe(topic, [](const nlohmann::json&) {
      g_dirty = true;
      redrawEverywhere();
    });
}

std::vector<Item> all(int64_t now) {
  refresh();
  std::vector<Item> out;
  out.reserve(g_timers.size() + g_countdowns.size());
  for (const auto& t : g_timers) {
    Item it;
    it.key = "t:" + t.id;
    it.id = t.id;
    it.name = t.name;
    it.imagePath = t.imagePath;
    it.running = t.runningSince.has_value();
    it.ms = core::currentElapsedMs(t, now);
    it.updatedAt = t.updatedAt;
    it.pinned = g_pins.count(it.key) > 0;
    out.push_back(std::move(it));
  }
  for (const auto& c : g_countdowns) {
    Item it;
    it.key = "c:" + c.id;
    it.isTimer = false;
    it.id = c.id;
    it.name = c.name;
    it.running = c.status == CountdownTimerStatus::Running;
    it.ms = core::currentRemainingMs(c, now);
    it.updatedAt = c.updatedAt;
    it.pinned = g_pins.count(it.key) > 0;
    out.push_back(std::move(it));
  }
  return out;
}

std::vector<Item> pinned(int64_t now) {
  std::vector<Item> out = all(now);
  std::erase_if(out, [](const Item& i) { return !i.pinned; });
  return out;
}

bool anyPinned() {
  refresh();
  if (g_pins.empty()) return false;
  return std::any_of(g_timers.begin(), g_timers.end(), [](const Timer& t) { return g_pins.count("t:" + t.id) > 0; }) ||
         std::any_of(g_countdowns.begin(), g_countdowns.end(),
                     [](const CountdownTimer& c) { return g_pins.count("c:" + c.id) > 0; });
}

Groups groups(int64_t now, size_t recentCount) {
  Groups g;
  for (auto& i : all(now)) (i.running ? g.active : g.recent).push_back(std::move(i));
  const auto newer = [](const Item& a, const Item& b) { return a.updatedAt > b.updatedAt; };
  std::stable_sort(g.active.begin(), g.active.end(), newer);
  std::stable_sort(g.recent.begin(), g.recent.end(), newer);
  if (g.recent.size() > recentCount) g.recent.resize(recentCount);
  return g;
}

std::string coverFile(const std::optional<std::string>& imagePath) {
  if (imagePath)
    if (std::string file = timers::storedImageFile(*imagePath); !file.empty()) return file;
  return assetsDir() + "/images/shiba-clock.png";
}

std::string clockText(const Item& item) {
  const ClockParts c = formatClock(static_cast<double>(item.ms));
  return c.hh + ":" + c.mm + ":" + c.ss;
}

void openInApp(const Item& item) {
  core::EventBus::instance().publish(core::topics::kOverlayOpenTimer,
                                     {{"kind", item.isTimer ? "timer" : "countdown"}, {"id", item.id}});
}

void togglePlay(const std::string& key) {
  auto db = app().db();
  if (!db) return;
  refresh();
  // The record is replaced right away, so the icon flips in this frame; the
  // data event reloads it.
  for (auto& t : g_timers) {
    if ("t:" + t.id != key) continue;
    const bool start = !t.runningSince.has_value();
    if (auto updated = start ? core::startTimer(*db, t.id) : core::pauseTimer(*db, t.id)) t = *updated;
    if (start && !g_pins.count(key)) setPinned(key, true);
    redrawEverywhere();
    return;
  }
  for (auto& c : g_countdowns) {
    if ("c:" + c.id != key) continue;
    const bool start = c.status != CountdownTimerStatus::Running;
    if (auto updated = start ? core::startCountdownTimer(*db, c.id) : core::pauseCountdownTimer(*db, c.id)) c = *updated;
    if (start && !g_pins.count(key)) setPinned(key, true);
    redrawEverywhere();
    return;
  }
}

void setPinned(const std::string& key, bool pinned) {
  if (pinned) g_pins.insert(key);
  else g_pins.erase(key);
  if (auto db = app().db()) core::setOverlayPin(*db, key, pinned);
  redrawEverywhere();
}

int msToNextTick(const std::vector<Item>& items) {
  int64_t next = -1;
  for (const auto& i : items) {
    if (!i.running) continue;
    // Elapsed time turns at the next whole second, remaining time just after it.
    const int64_t left = i.isTimer ? 1000 - i.ms % 1000 : i.ms % 1000 + 1;
    if (next < 0 || left < next) next = left;
  }
  return next < 0 ? -1 : static_cast<int>(std::max<int64_t>(next, 50) + 5);
}

bool overlayShowing() { return g_overlayShowing; }

void setOverlayShowing(bool showing) {
  if (g_overlayShowing == showing) return;
  g_overlayShowing = showing;
  requestRedraw();
}

}  // namespace shiba::ui::quick
