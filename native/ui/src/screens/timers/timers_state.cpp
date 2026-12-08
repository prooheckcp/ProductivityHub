#include "screens/timers/timers_state.hpp"

#include <algorithm>
#include <atomic>
#include <set>

#include "screens/timers/timer_images.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::timers {
namespace {

struct State {
  TimersState pub;
  std::set<std::string> pins;
  std::atomic<bool> timersDirty{true};
  std::atomic<bool> pinsDirty{true};
  bool subscribed = false;
};

State& state() {
  static State s;
  return s;
}

void subscribeOnce() {
  State& s = state();
  if (s.subscribed) return;
  s.subscribed = true;
  auto& bus = core::EventBus::instance();
  // Handlers run on the publishing thread: only flip flags (the bus wake hook
  // makes the loop draw a frame, which reloads).
  bus.subscribe(core::topics::kTimersChanged, [](const nlohmann::json&) { state().timersDirty = true; });
  bus.subscribe(core::topics::kOverlayPinsChanged, [](const nlohmann::json&) { state().pinsDirty = true; });
  bus.subscribe(core::topics::kIdentityChanged, [](const nlohmann::json&) {
    state().timersDirty = true;
    state().pinsDirty = true;
  });
}

void reloadTimers() {
  State& s = state();
  s.timersDirty = false;
  auto db = app().db();
  s.pub.timers = db ? core::listTimers(*db) : std::vector<Timer>{};
  s.pub.loading = false;
}

void reloadPins() {
  State& s = state();
  s.pinsDirty = false;
  auto db = app().db();
  s.pins.clear();
  if (db)
    for (auto& k : core::listOverlayPins(*db)) s.pins.insert(k);
}

void replaceLocal(const std::optional<Timer>& t) {
  if (!t) return;
  for (Timer& x : state().pub.timers)
    if (x.id == t->id) x = *t;
  requestRedraw();
}

}  // namespace

const TimersState& useTimers() {
  subscribeOnce();
  if (state().timersDirty) reloadTimers();
  return state().pub;
}

const Timer* findTimer(const std::string& id) {
  for (const Timer& t : useTimers().timers)
    if (t.id == id) return &t;
  return nullptr;
}

std::optional<Timer> createTimer(const TimerFormInput& input) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto timer = core::createTimer(*db, input);
  if (timer) {
    core::recordTimerCreated(*db);
    state().pub.timers.push_back(*timer);
    requestRedraw();
  }
  return timer;
}

std::optional<Timer> updateTimer(const std::string& id, const TimerFormInput& patch) {
  auto db = app().db();
  if (!db) return std::nullopt;
  Opt<std::string> oldImage;
  if (const Timer* existing = findTimer(id)) oldImage = existing->imagePath;
  auto updated = core::updateTimer(*db, id, patch);
  if (oldImage && oldImage != patch.imagePath) deleteImageIfExists(oldImage);
  replaceLocal(updated);
  return updated;
}

void removeTimer(const std::string& id) {
  auto db = app().db();
  if (!db) return;
  Opt<std::string> image;
  if (const Timer* t = findTimer(id)) image = t->imagePath;
  core::deleteTimer(*db, id);
  core::removeOverlayPin(*db, "t:" + id);
  deleteImageIfExists(image);
  auto& list = state().pub.timers;
  list.erase(std::remove_if(list.begin(), list.end(), [&](const Timer& t) { return t.id == id; }), list.end());
  requestRedraw();
}

std::optional<Timer> startTimer(const std::string& id) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto t = core::startTimer(*db, id);
  // Starting a timer auto-pins it to the overlay / in-app corner.
  core::setOverlayPin(*db, "t:" + id, true);
  replaceLocal(t);
  return t;
}

std::optional<Timer> pauseTimer(const std::string& id) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto t = core::pauseTimer(*db, id);
  replaceLocal(t);
  return t;
}

std::optional<Timer> resetTimer(const std::string& id) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto t = core::resetTimer(*db, id);
  replaceLocal(t);
  return t;
}

std::optional<Timer> setManualTime(const std::string& id, int64_t ms) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto t = core::setManualTime(*db, id, ms);
  replaceLocal(t);
  return t;
}

bool isOverlayPinned(const std::string& key) {
  subscribeOnce();
  if (state().pinsDirty) reloadPins();
  return state().pins.count(key) > 0;
}

void setOverlayPinned(const std::string& key, bool pinned) {
  auto db = app().db();
  if (!db) return;
  const auto next = core::setOverlayPin(*db, key, pinned);
  state().pins = std::set<std::string>(next.begin(), next.end());
  state().pinsDirty = false;
  requestRedraw();
}

void toggleOverlayPin(const std::string& key) { setOverlayPinned(key, !isOverlayPinned(key)); }

void removeOverlayPinKey(const std::string& key) {
  auto db = app().db();
  if (!db) return;
  core::removeOverlayPin(*db, key);
  state().pins.erase(key);
  requestRedraw();
}

}  // namespace shiba::ui::timers
