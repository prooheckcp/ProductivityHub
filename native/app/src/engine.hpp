// The background engine: what src/main/index.ts starts in app.whenReady() and
// stops in 'before-quit'.
//   - appTracker.ts: platform::ForegroundWatcher -> core::AppTracker, onTick()
//     every 5 s (60 s checkpoints), sessions appended to the app-usage store.
//   - codeTracker.ts: net::HeartbeatServer -> core::CodeTracker, sweep every
//     30 s, sessions appended to the code-sessions store.
//   - clockWatcher, deadlineNotifier, recurringTaskWatcher, timerTaskWatcher and
//     calendarWatcher (reminders): core::logic watchers at their k*IntervalMs
//     cadences; their actions go to the stores, notifications, the alarm sound
//     and EventBus topics.
// One engine thread runs the watchers and tracker ticks; the foreground watcher
// and the heartbeat server call in from their own threads. The engine is bound
// to one database: an identity switch is stop() then start(newDb). The
// heartbeat server keeps running across switches (its port stays the same).
#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/logic/app_tracker.hpp"
#include "shiba/core/logic/code_tracker.hpp"
#include "shiba/core/logic/watchers.hpp"
#include "shiba/platform/foreground.hpp"

namespace shiba::net {
class HeartbeatServer;
}

class Engine {
 public:
  Engine();
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  // Starts the heartbeat server (first call only; port from SHIBA_HEARTBEAT_PORT,
  // default 51820, 0 = any free port; a bind failure is logged and ignored), the
  // trackers and the watchers on `db`.
  void start(std::shared_ptr<shiba::core::Database> db);
  // Closes the in-progress app and coding sessions into the database the engine
  // was started on and joins the engine thread. Safe to call twice.
  void stop();
  // stop() plus the heartbeat server (quit).
  void shutdown();

  int heartbeatPort() const;
  std::optional<shiba::core::LiveAppUsage> liveAppUsage() const;
  std::optional<shiba::core::LiveCodingSession> liveCodingSession() const;
  // Settings > Code tracker: getStatus() (port + live session) and resetStats()
  // (drops the in-progress session without storing it). Thread safe.
  shiba::CodeTrackerStatus codeTrackerStatus() const;
  void resetCodeTracker();

  // Applies watcher actions (exposed for tests). Returns true when a RingAlert
  // was among them.
  static bool applyActions(const std::vector<shiba::core::WatcherAction>& actions, shiba::core::Database& db,
                           int64_t now);

 private:
  void run();
  void flush(std::vector<shiba::AppUsageSession> apps, std::vector<shiba::CodingSession> codes);

  mutable std::mutex mutex_;  // guards everything below except thread_ and fg_
  std::condition_variable cv_;
  bool running_ = false;
  std::shared_ptr<shiba::core::Database> db_;
  std::unique_ptr<shiba::core::AppTracker> appTracker_;
  std::unique_ptr<shiba::core::CodeTracker> codeTracker_;
  std::vector<shiba::AppUsageSession> pendingApps_;
  std::vector<shiba::CodingSession> pendingCodes_;
  std::unique_ptr<shiba::net::HeartbeatServer> server_;
  bool serverTried_ = false;
  int port_ = 0;

  // Watcher inputs are cached and re-read only after their store publishes a
  // change: the 1 s clock check then costs no database work at all.
  struct Dirty {
    std::atomic<bool> clock{true}, todo{true}, timers{true}, calendar{true};
  };
  std::shared_ptr<Dirty> dirty_ = std::make_shared<Dirty>();
  std::vector<uint64_t> subscriptions_;

  std::thread thread_;
  shiba::platform::ForegroundWatcher foreground_;
};

// store/achievements.ts: an OS notification per unlocked achievement, next to
// the in-app popup. Subscribes once to topics::kAchievementsUnlocked.
void installAchievementNotifications();

// Notifications and the alarm sound, or only a log line when
// SHIBA_ALERTS_LOG_ONLY=1 (development runs that should not disturb anyone).
void engineNotify(const std::string& title, const std::string& body);
void engineRing();
