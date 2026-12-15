// Cloud sync: a port of src/renderer/src/sync/syncEngine.ts plus the login
// reconcile from AuthContext.tsx (completeLogin). Pacing is unchanged:
//  - the engine ticks every 60 s;
//  - changed leaderboard rows go up at most every 5 minutes (only rows whose
//    content changed since this session last sent them);
//  - the full `user_data.bundle` snapshot goes up at most every 6 hours, and only
//    when its signature changed; the last backup time is persisted;
//  - hiding the window or quitting flushes the leaderboards early, never the snapshot.
// Data comes in through callbacks, so net/ does not depend on core's stores.
// Bundles are nlohmann::json with the TypeScript key names (DataBundle).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"
#include "shiba/net/interfaces.hpp"
#include "shiba/net/leaderboard.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::net {

inline constexpr int64_t kSyncTickMs = 60 * 1000;
inline constexpr int64_t kLeaderboardIntervalMs = 5 * 60 * 1000;
inline constexpr int64_t kBackupIntervalMs = 6 * 60 * 60 * 1000;

// ---- Bundle helpers on JSON (shared/syncBundle.ts, syncEngine.ts) ----

// True when a (possibly partial) bundle holds user content worth keeping.
bool bundleHasData(const nlohmann::json& bundle);
// pickSyncedSettings(): only backgroundGradient, font, textColor, language.
nlohmann::json pickSyncedSettings(const nlohmann::json& settings);
// The bundle as uploaded: machine-only settings removed.
nlohmann::json toCloudBundle(const nlohmann::json& bundle);
// Sum of durationMs over timer, app-usage and coding sessions.
int64_t computeTotalTrackedMs(const nlohmann::json& bundle);
// syncEngine.ts signature(): cheap content signature deciding re-uploads.
std::string bundleSignature(const nlohmann::json& bundle);

// ---- user_data ----

struct RemoteData {
  nlohmann::json bundle;  // Partial<DataBundle>
  int64_t totalTrackedMs = 0;
  std::string updatedAt;
};

struct PullResult {
  std::optional<RemoteData> remote;  // empty when the account has no row
  std::optional<std::string> error;  // pullRemote() threw
};

PullResult pullRemote(SupabaseClient& client, const std::string& userId);
// Upserts {user_id, bundle (cloud form), total_tracked_ms}; on success records
// the backup time under `sync:last-backup-at:<userId>`.
// The snapshot can be tens of MB, so the upload gets a long timeout; `cancel`
// aborts it (app quitting).
std::optional<std::string> pushRemote(SupabaseClient& client, KeyValueStore& kv, const std::string& userId,
                                      const nlohmann::json& bundle, int64_t nowMs, const std::atomic<bool>* cancel = nullptr);
inline constexpr long kBackupUploadTimeoutMs = 10 * 60 * 1000;
// After a failed snapshot upload, wait before trying again: 15 min, doubling, capped at the backup interval.
inline constexpr int64_t kBackupRetryBaseMs = 15 * 60 * 1000;

std::string lastBackupKey(const std::string& userId);
int64_t readLastBackupAt(KeyValueStore& kv, const std::string& userId);
void writeLastBackupAt(KeyValueStore& kv, const std::string& userId, int64_t at);

// ---- Push engine ----

struct SyncDataSource {
  // window.api.auth.getState(): checked before every push so one identity's data
  // is never sent under another identity's user id.
  std::function<shiba::AuthState()> authState;
  // Leaderboard rows from core-logic's aggregation (UTC day / ISO week).
  std::function<std::vector<CodingLeaderboardRow>()> codingLeaderboardRows;
  std::function<std::vector<AppLeaderboardRow>()> appLeaderboardRows;
  // The full DataBundle as JSON (core's json_models). Only called when a backup
  // is due and the signature changed.
  std::function<nlohmann::json()> bundle;
  // Optional cheap signature. When empty, bundleSignature(bundle()) is used.
  std::function<std::string()> signature;
  // Optional. Runs after every backup attempt (uploaded, unchanged or failed),
  // once the engine's own copy of the bundle is gone: drop caches here.
  std::function<void()> backupFinished;
};

struct PushEngineOptions {
  Clock now;  // default core::nowMs
  int64_t tickMs = kSyncTickMs;
  int64_t leaderboardIntervalMs = kLeaderboardIntervalMs;
  int64_t backupIntervalMs = kBackupIntervalMs;
};

struct FlushReport {
  bool ran = false;                // false: busy, stopped, nothing due, or identity mismatch
  bool leaderboardsDue = false;
  bool backupDue = false;
  int codingRowsSent = 0;
  int appRowsSent = 0;
  bool backupUploaded = false;
  std::optional<std::string> error;  // first error; retried on a later tick
};

class PushEngine {
 public:
  PushEngine(std::shared_ptr<SupabaseClient> client, std::string userId, SyncDataSource source,
             std::shared_ptr<KeyValueStore> kv, PushEngineOptions options = {});
  ~PushEngine();

  // One flush; never runs two at once (returns {ran=false} when busy).
  FlushReport flush(bool forceLeaderboards);
  // Background thread: flush(true) now, then flush(false) every tickMs.
  void start();
  // stop() is the cleanup startPushEngine() returns.
  void stop();
  // visibilitychange -> hidden: flush the leaderboards early (on the engine
  // thread when started, inline otherwise).
  void onWindowHidden();
  // beforeunload: synchronous leaderboard flush before quitting.
  void onQuit();

  const std::string& userId() const { return userId_; }

 private:
  int64_t now() const;
  FlushReport flushImpl(bool forceLeaderboards, bool allowBackup);
  std::shared_ptr<SupabaseClient> client_;
  std::string userId_;
  SyncDataSource source_;
  std::shared_ptr<KeyValueStore> kv_;
  PushEngineOptions options_;

  std::atomic<bool> stopped_{false};
  std::atomic<bool> busy_{false};
  int64_t lastLeaderboardAt_ = 0;
  std::string lastBackupSignature_;
  int backupFailures_ = 0;
  int64_t backupRetryAt_ = 0;  // no snapshot attempt before this time (after failures)
  std::atomic<bool> cancelUploads_{false};
  SentRows codingRowsSent_;
  SentRows appRowsSent_;

  std::mutex threadMutex_;
  std::condition_variable cv_;
  std::thread thread_;
  bool threadStop_ = false;
  bool forcePending_ = false;
};

// ---- Login reconcile (AuthContext.tsx completeLogin) ----

struct LoginHooks {
  std::function<shiba::AuthState()> getAuthState;
  std::function<nlohmann::json()> getBundle;                       // bundle of the active folder
  std::function<void(const std::string& userId)> setAccountIdentity;  // setIdentity('account', id, true)
  std::function<void(const nlohmann::json& bundle)> restoreBundle;  // replaces the active folder's data
  std::function<void(const std::string& userId)> claimGuestData;   // auth.claimGuestData(id)
  std::function<bool()> askUpload;  // "upload local data?" prompt; blocks until answered
};

enum class LoginOutcome {
  LocalDataKept,      // this machine already had data for the account: authoritative, untouched
  RestoredFromCloud,  // fresh machine: the cloud bundle was restored
  AdoptedGuestData,   // empty account, unclaimed guest data, user said yes
  DeclinedGuestData,  // empty account, unclaimed guest data, user said no
  StartedEmpty,       // empty account and nothing to adopt
};

struct LoginResult {
  LoginOutcome outcome = LoginOutcome::LocalDataKept;
  bool pullFailed = false;
  bool pushed = false;
  std::optional<std::string> pushError;  // offline: the push engine retries later
};

LoginResult completeLogin(SupabaseClient& client, KeyValueStore& kv, const std::string& userId, const LoginHooks& hooks,
                          Clock now = {});

}  // namespace shiba::net
