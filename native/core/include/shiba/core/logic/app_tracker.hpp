// Port of the state machine in src/main/appTracker.ts. No I/O: the platform
// layer reports the foreground app, the engine calls onTick() periodically, and
// finished sessions come out through the sink (the app appends them to the store).
#pragma once

#include <functional>
#include <string>

#include "shiba/core/models.hpp"

namespace shiba::core {

inline constexpr int64_t kAppTrackerPollIntervalMs = 5000;  // TS polling cadence; a good onTick() cadence
inline constexpr int64_t kAppTrackerMinDurationMs = 1000;
// Bounds crash data loss: a long-running session gets flushed to disk in
// chunks instead of staying in memory until the app switches or quits.
inline constexpr int64_t kAppTrackerCheckpointMs = 60 * 1000;

struct ActiveApp {
  std::string name;
  Opt<std::string> path;
};

// currentAppUsage(): the in-progress session, so stats can include "right now".
struct LiveAppUsage {
  std::string appName;
  Opt<std::string> appPath;
  TimeMs startedAt = 0;
};

// The macOS name clean-up the TS did on osascript output: drop a trailing
// ".app" (case-insensitive).
std::string normalizeActiveAppName(const std::string& rawName);

class AppTracker {
 public:
  using SessionSink = std::function<void(const AppUsageSession&)>;
  using IdGenerator = std::function<std::string()>;

  // `ids` defaults to newId(); tests pass a deterministic generator.
  explicit AppTracker(SessionSink sink, IdGenerator ids = {});

  // One observation of the foreground app (TS: one poll()). nullopt means no
  // foreground app could be read, which closes the current session.
  void poll(const Opt<ActiveApp>& active, TimeMs now);

  // Event-driven entry points for the native engine:
  // the foreground app changed (or became unknown)...
  void onForegroundChanged(const Opt<ActiveApp>& active, TimeMs now) { poll(active, now); }
  // ...and a periodic tick while the same app stays in front, which performs the
  // 60 s checkpoint. Equivalent to a TS poll that saw the same app again.
  void onTick(TimeMs now);

  // stopAppTracker(): closes the current session.
  void stop(TimeMs now) { finalizeCurrentSession(now); }

  Opt<LiveAppUsage> currentAppUsage() const;

 private:
  void finalizeCurrentSession(TimeMs now);

  SessionSink sink_;
  IdGenerator ids_;
  Opt<ActiveApp> current_;
  Opt<TimeMs> currentStart_;
};

}  // namespace shiba::core
