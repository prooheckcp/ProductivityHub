// Process-wide publish/subscribe bus. Replaces the TypeScript `broadcast()` channel
// (main/broadcast.ts) and the renderer's polling: stores publish a topic after
// every committed change, screens subscribe and mark themselves dirty.
//
// Handlers run synchronously on the publishing thread. A handler that touches
// ImGui state must hop to the UI thread with MainQueue::post(). The app sets a
// wake hook so that any publish wakes the event loop.
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace shiba::core {

// Topic names. Data-changed topics are "<store>:changed"; the rest keep the
// TypeScript channel names.
namespace topics {
inline constexpr const char* kTimersChanged = "timers:changed";              // timers + timer sessions
inline constexpr const char* kAppUsageChanged = "app-usage:changed";
inline constexpr const char* kCodeSessionsChanged = "code-sessions:changed";  // incl. imported coding
inline constexpr const char* kTodoChanged = "todo:changed";
inline constexpr const char* kNotesChanged = "notes:changed";
inline constexpr const char* kCalendarChanged = "calendar:changed";
inline constexpr const char* kClockChanged = "clock:changed";                // alarms, world clocks
inline constexpr const char* kSettingsChanged = "settings:changed";
inline constexpr const char* kIdentityChanged = "identity:changed";          // active data folder switched
inline constexpr const char* kOverlayPinsChanged = "overlay:pins-changed";
inline constexpr const char* kAchievementsChanged = "achievements:changed";    // counters or unlocks changed
inline constexpr const char* kAchievementsUnlocked = "achievements:unlocked";  // payload: array of ids
inline constexpr const char* kRecurringTaskDue = "todo:recurring-due";         // payload: {id, name}
inline constexpr const char* kCalendarReminder = "calendar:reminder";
inline constexpr const char* kAuthDeepLink = "auth:deep-link";                 // payload: url string
inline constexpr const char* kOverlayOpenTimer = "overlay:open-timer";         // payload: {kind, id}
inline constexpr const char* kToast = "ui:toast";                              // payload: {text, kind}
}  // namespace topics

class EventBus {
 public:
  using Handler = std::function<void(const nlohmann::json& payload)>;
  using SubscriptionId = uint64_t;

  static EventBus& instance();

  SubscriptionId subscribe(const std::string& topic, Handler handler);
  void unsubscribe(SubscriptionId id);
  void publish(const std::string& topic, const nlohmann::json& payload = nullptr);

  // Called after every publish, from the publishing thread. The app uses it to
  // push an SDL user event so the UI loop wakes up and redraws.
  void setWakeHook(std::function<void()> hook);

 private:
  struct Entry {
    SubscriptionId id;
    Handler handler;
  };
  std::mutex mutex_;
  std::unordered_map<std::string, std::vector<Entry>> handlers_;
  std::function<void()> wake_;
  SubscriptionId nextId_ = 1;
};

}  // namespace shiba::core
