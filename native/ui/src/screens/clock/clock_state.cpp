#include "screens/clock/clock_state.hpp"

#include <algorithm>
#include <atomic>

#include "screens/timers/timers_state.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::clock {
namespace {

struct State {
  ClockState pub;
  std::atomic<bool> dirty{true};
  bool subscribed = false;
};

State& state() {
  static State s;
  return s;
}

template <typename T>
void replaceById(std::vector<T>& list, const std::optional<T>& item) {
  if (!item) return;
  for (T& x : list)
    if (x.id == item->id) x = *item;
}

}  // namespace

const ClockState& useClock() {
  State& s = state();
  if (!s.subscribed) {
    s.subscribed = true;
    auto& bus = core::EventBus::instance();
    // Publishing thread: only flip the flag; the bus wake hook draws a frame.
    bus.subscribe(core::topics::kClockChanged, [](const nlohmann::json&) { state().dirty = true; });
    bus.subscribe(core::topics::kIdentityChanged, [](const nlohmann::json&) { state().dirty = true; });
  }
  if (s.dirty) {
    s.dirty = false;
    auto db = app().db();
    s.pub.alarms = db ? core::listAlarms(*db) : std::vector<Alarm>{};
    s.pub.countdownTimers = db ? core::listCountdownTimers(*db) : std::vector<CountdownTimer>{};
    s.pub.loading = false;
  }
  return s.pub;
}

void createAlarm(const AlarmFormInput& input) {
  if (auto db = app().db()) {
    if (auto a = core::createAlarm(*db, input)) state().pub.alarms.push_back(*a);
  }
  requestRedraw();
}

void updateAlarm(const std::string& id, const AlarmFormInput& patch) {
  if (auto db = app().db()) replaceById(state().pub.alarms, core::updateAlarm(*db, id, patch));
  requestRedraw();
}

void removeAlarm(const std::string& id) {
  if (auto db = app().db()) core::deleteAlarm(*db, id);
  auto& l = state().pub.alarms;
  l.erase(std::remove_if(l.begin(), l.end(), [&](const Alarm& a) { return a.id == id; }), l.end());
  requestRedraw();
}

void setAlarmEnabled(const Alarm& alarm, bool enabled) {
  updateAlarm(alarm.id, AlarmFormInput{alarm.name, alarm.hour, alarm.minute, alarm.repeat, alarm.daysOfWeek, enabled});
}

void createCountdownTimer(const CountdownTimerFormInput& input) {
  if (auto db = app().db()) {
    if (auto t = core::createCountdownTimer(*db, input)) state().pub.countdownTimers.push_back(*t);
  }
  requestRedraw();
}

void removeCountdownTimer(const std::string& id) {
  if (auto db = app().db()) core::deleteCountdownTimer(*db, id);
  timers::removeOverlayPinKey("c:" + id);
  auto& l = state().pub.countdownTimers;
  l.erase(std::remove_if(l.begin(), l.end(), [&](const CountdownTimer& t) { return t.id == id; }), l.end());
  requestRedraw();
}

void startCountdownTimer(const std::string& id) {
  if (auto db = app().db()) replaceById(state().pub.countdownTimers, core::startCountdownTimer(*db, id));
  timers::setOverlayPinned("c:" + id, true);
  requestRedraw();
}

void pauseCountdownTimer(const std::string& id) {
  if (auto db = app().db()) replaceById(state().pub.countdownTimers, core::pauseCountdownTimer(*db, id));
  requestRedraw();
}

void restartCountdownTimer(const std::string& id) {
  if (auto db = app().db()) replaceById(state().pub.countdownTimers, core::restartCountdownTimer(*db, id));
  requestRedraw();
}

}  // namespace shiba::ui::clock
