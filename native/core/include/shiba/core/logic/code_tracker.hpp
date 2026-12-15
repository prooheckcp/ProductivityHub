// Port of the state machine in src/main/codeTracker.ts. The HTTP server lives in
// net/; it parses each request with parseHeartbeatBody() and forwards it to
// CodeTracker::onHeartbeat(). Finished sessions come out through the sink.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

// A file only keeps "accumulating time" while heartbeats keep arriving from
// the VS Code extension (which only sends one while the user is actively
// typing) — once they stop for this long, the session is closed even though
// the file may still be open on screen.
inline constexpr int64_t kCodeIdleTimeoutMs = 5 * 60 * 1000;
// Bounds crash data loss for one long continuous typing streak, same reasoning
// as the app tracker's checkpoint.
inline constexpr int64_t kCodeCheckpointMs = 60 * 1000;
// The extension throttles heartbeats to one per 30s per file while typing
// continuously, so a real gap between two heartbeats for the "current"
// stretch should never be much more than that. Anyone hitting the HTTP
// endpoint directly could otherwise send two heartbeats minutes apart and have
// the entire gap credited as active coding time — this caps how much any
// single gap can contribute.
inline constexpr int64_t kMaxHeartbeatGapMs = 60 * 1000;
inline constexpr int64_t kCodeSweepIntervalMs = 30 * 1000;  // call onSweep() this often
inline constexpr int64_t kLast24hMs = 24LL * 60 * 60 * 1000;

struct HeartbeatPayload {
  std::string filePath;
  std::string fileName;
  Opt<std::string> projectName;
  std::string language;
};

// currentCodingSession(): the in-progress session.
struct LiveCodingSession {
  std::string filePath;
  std::string fileName;
  Opt<std::string> projectName;
  std::string language;
  TimeMs startedAt = 0;
};

// What the POST /heartbeat handler does with a request body: JSON-parse it,
// require filePath and language, default fileName to the path's basename and
// projectName to null. On failure `error` holds the 400 response text.
struct HeartbeatParseResult {
  bool ok = false;
  HeartbeatPayload payload;
  std::string error;
};
HeartbeatParseResult parseHeartbeatBody(const std::string& body);

class CodeTracker {
 public:
  using SessionSink = std::function<void(const CodingSession&)>;
  using IdGenerator = std::function<std::string()>;

  explicit CodeTracker(SessionSink sink, IdGenerator ids = {});

  // handleHeartbeat(). The language is resolved from the file extension first.
  void onHeartbeat(const HeartbeatPayload& rawPayload, TimeMs now);
  // sweepIdle(): closes out a session whose heartbeat stream just stopped
  // entirely (editor closed, computer slept) — the check inside onHeartbeat only
  // fires on the *next* heartbeat, which may never come.
  void onSweep(TimeMs now);
  // stopCodeTracker(): finalizes at the last heartbeat (or now).
  void stop(TimeMs now);
  // resetCodeTracking(): drops the in-progress session without persisting it.
  void reset();

  Opt<LiveCodingSession> currentCodingSession() const;
  Opt<TimeMs> lastHeartbeatAt() const { return lastHeartbeatAt_; }
  CodeTrackerStatus status(int port) const;
  // getLast24hCodingMs(): stored sessions plus the live one, last 24 hours.
  int64_t last24hCodingMs(const std::vector<CodingSession>& stored, TimeMs now) const;

 private:
  void finalizeCurrent(TimeMs endedAt);

  SessionSink sink_;
  IdGenerator ids_;
  Opt<LiveCodingSession> current_;
  Opt<TimeMs> lastHeartbeatAt_;
};

}  // namespace shiba::core
