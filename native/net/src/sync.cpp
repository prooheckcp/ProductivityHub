#include "shiba/net/sync.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "shiba/core/time_util.hpp"

namespace shiba::net {

namespace {

size_t arrayLen(const nlohmann::json& bundle, const char* key) {
  if (!bundle.is_object()) return 0;
  auto it = bundle.find(key);
  return it != bundle.end() && it->is_array() ? it->size() : 0;
}

int64_t sumDurations(const nlohmann::json& bundle, const char* key) {
  int64_t total = 0;
  if (!bundle.is_object()) return 0;
  auto it = bundle.find(key);
  if (it == bundle.end() || !it->is_array()) return 0;
  for (const auto& s : *it) {
    if (!s.is_object()) continue;
    auto d = s.find("durationMs");
    if (d == s.end()) continue;
    if (d->is_number_integer()) total += d->get<int64_t>();
    else if (d->is_number()) total += static_cast<int64_t>(d->get<double>());
  }
  return total;
}

int64_t jsonInt(const nlohmann::json& v) {
  if (v.is_number_integer()) return v.get<int64_t>();
  if (v.is_number()) return static_cast<int64_t>(v.get<double>());
  if (v.is_string()) {
    try {
      return static_cast<int64_t>(std::stod(v.get<std::string>()));
    } catch (...) {
    }
  }
  return 0;
}

std::string restErrorText(const RestError& e) {
  if (!e.message.empty()) return e.message;
  if (!e.details.empty()) return e.details;
  return "request failed (" + std::to_string(e.status) + ")";
}

}  // namespace

// ---- Bundle helpers ----

bool bundleHasData(const nlohmann::json& bundle) {
  for (const char* key : {"timers", "timerSessions", "tasks", "projects", "notes", "appUsageSessions", "codingSessions",
                          "alarms", "countdownTimers"})
    if (arrayLen(bundle, key) > 0) return true;
  return false;
}

nlohmann::json pickSyncedSettings(const nlohmann::json& settings) {
  nlohmann::json out = nlohmann::json::object();
  if (!settings.is_object()) return out;
  // JSON.stringify drops undefined, so absent keys stay absent; null stays null.
  for (const char* key : {"backgroundGradient", "font", "textColor", "language"}) {
    auto it = settings.find(key);
    if (it != settings.end()) out[key] = *it;
  }
  return out;
}

nlohmann::json toCloudBundle(const nlohmann::json& bundle) {
  nlohmann::json out = bundle;
  if (out.is_object()) out["settings"] = pickSyncedSettings(bundle.value("settings", nlohmann::json::object()));
  return out;
}

int64_t computeTotalTrackedMs(const nlohmann::json& bundle) {
  return sumDurations(bundle, "timerSessions") + sumDurations(bundle, "appUsageSessions") +
         sumDurations(bundle, "codingSessions");
}

std::string bundleSignature(const nlohmann::json& bundle) {
  nlohmann::json counts = nlohmann::json::array();
  for (const char* key : {"timers", "timerSessions", "tasks", "projects", "categories", "notes", "noteGroups",
                          "noteFiles", "alarms", "countdownTimers", "appUsageSessions", "codingSessions"})
    counts.push_back(arrayLen(bundle, key));
  size_t achievements = 0;
  if (bundle.is_object() && bundle.contains("achievements") && bundle["achievements"].is_object()) {
    const auto& a = bundle["achievements"];
    if (a.contains("unlocked") && a["unlocked"].is_object()) achievements = a["unlocked"].size();
  }
  nlohmann::json sig = {{"t", computeTotalTrackedMs(bundle)},
                        {"counts", counts},
                        {"settings", pickSyncedSettings(bundle.is_object() ? bundle.value("settings", nlohmann::json::object())
                                                                           : nlohmann::json::object())},
                        {"achievements", achievements}};
  return sig.dump();
}

// ---- user_data ----

std::string lastBackupKey(const std::string& userId) { return "sync:last-backup-at:" + userId; }

int64_t readLastBackupAt(KeyValueStore& kv, const std::string& userId) {
  try {
    auto v = kv.getItem(lastBackupKey(userId));
    if (!v || v->empty()) return 0;
    return static_cast<int64_t>(std::stod(*v));  // Number(...) || 0
  } catch (...) {
    return 0;
  }
}

void writeLastBackupAt(KeyValueStore& kv, const std::string& userId, int64_t at) {
  try {
    kv.setItem(lastBackupKey(userId), std::to_string(at));
  } catch (...) {
    // Storage unavailable: worst case the next launch backs up once more.
  }
}

PullResult pullRemote(SupabaseClient& client, const std::string& userId) {
  PullResult out;
  RestResult r = client.select("user_data", "bundle, total_tracked_ms, updated_at", {{"user_id", userId}}, true);
  if (r.error) {
    out.error = restErrorText(*r.error);
    return out;
  }
  if (r.data.is_null()) return out;
  RemoteData d;
  d.bundle = r.data.contains("bundle") && !r.data["bundle"].is_null() ? r.data["bundle"] : nlohmann::json::object();
  d.totalTrackedMs = r.data.contains("total_tracked_ms") ? jsonInt(r.data["total_tracked_ms"]) : 0;
  d.updatedAt = r.data.contains("updated_at") && r.data["updated_at"].is_string() ? r.data["updated_at"].get<std::string>() : "";
  out.remote = std::move(d);
  return out;
}

std::optional<std::string> pushRemote(SupabaseClient& client, KeyValueStore& kv, const std::string& userId,
                                      const nlohmann::json& bundle, int64_t nowMs, const std::atomic<bool>* cancel) {
  // Machine-only settings never leave this device.
  nlohmann::json row = {{"user_id", userId}, {"bundle", toCloudBundle(bundle)}, {"total_tracked_ms", computeTotalTrackedMs(bundle)}};
  RestResult r = client.upsert("user_data", row, "user_id", kBackupUploadTimeoutMs, cancel);
  if (r.error) return restErrorText(*r.error);
  writeLastBackupAt(kv, userId, nowMs);
  return std::nullopt;
}

// ---- PushEngine ----

PushEngine::PushEngine(std::shared_ptr<SupabaseClient> client, std::string userId, SyncDataSource source,
                       std::shared_ptr<KeyValueStore> kv, PushEngineOptions options)
    : client_(std::move(client)),
      userId_(std::move(userId)),
      source_(std::move(source)),
      kv_(std::move(kv)),
      options_(std::move(options)) {
  if (!kv_) kv_ = std::make_shared<MemoryKeyValueStore>();
}

PushEngine::~PushEngine() { stop(); }

int64_t PushEngine::now() const { return options_.now ? options_.now() : core::nowMs(); }

FlushReport PushEngine::flush(bool forceLeaderboards) { return flushImpl(forceLeaderboards, true); }

FlushReport PushEngine::flushImpl(bool forceLeaderboards, bool allowBackup) {
  FlushReport report;
  // A snapshot upload can outlast a tick; never run two flushes at once.
  if (stopped_.load()) return report;
  bool expected = false;
  if (!busy_.compare_exchange_strong(expected, true)) return report;
  struct Release {
    std::atomic<bool>& flag;
    ~Release() { flag.store(false); }
  } release{busy_};

  const int64_t t = now();
  report.leaderboardsDue = forceLeaderboards || t - lastLeaderboardAt_ >= options_.leaderboardIntervalMs;
  // A failed upload used to stay "due" and re-send the whole snapshot every tick
  // (16 MB a minute for a long-time user); failures now back off.
  report.backupDue = allowBackup && t >= backupRetryAt_ && t - readLastBackupAt(*kv_, userId_) >= options_.backupIntervalMs;
  if (!report.leaderboardsDue && !report.backupDue) return report;

  try {
    // Never push one identity's data under another identity's user id.
    shiba::AuthState identity = source_.authState ? source_.authState() : shiba::AuthState{};
    if (identity.mode != shiba::AuthMode::Account || identity.userId.value_or("") != userId_) return report;
    report.ran = true;

    // Each push is independent: a user_data failure must not block the
    // leaderboards, and vice versa. Failures retry on a later tick.
    if (report.leaderboardsDue) {
      auto coding = source_.codingLeaderboardRows ? source_.codingLeaderboardRows() : std::vector<CodingLeaderboardRow>{};
      auto apps = source_.appLeaderboardRows ? source_.appLeaderboardRows() : std::vector<AppLeaderboardRow>{};
      PushResult a = pushCodingLeaderboard(*client_, userId_, coding, &codingRowsSent_);
      PushResult b = pushAppLeaderboard(*client_, userId_, apps, &appRowsSent_);
      report.codingRowsSent = a.sentRows;
      report.appRowsSent = b.sentRows;
      if (!a.error && !b.error) lastLeaderboardAt_ = t;
      else report.error = a.error ? a.error : b.error;
    }
    if (report.backupDue) {
      struct Finished {  // declared before the bundle, so it runs after the bundle is freed
        const std::function<void()>& fn;
        ~Finished() {
          if (fn) fn();
        }
      } finished{source_.backupFinished};
      std::optional<nlohmann::json> bundle;
      std::string sig;
      if (source_.signature) {
        sig = source_.signature();
      } else if (source_.bundle) {
        bundle = source_.bundle();
        sig = bundleSignature(*bundle);
      }
      if (source_.bundle && sig != lastBackupSignature_) {
        if (!bundle) bundle = source_.bundle();
        auto err = pushRemote(*client_, *kv_, userId_, *bundle, t, &cancelUploads_);
        if (err) {
          if (!report.error) report.error = err;
          ++backupFailures_;
          const int shift = std::min(backupFailures_ - 1, 8);
          backupRetryAt_ = t + std::min<int64_t>(kBackupRetryBaseMs << shift, options_.backupIntervalMs);
        } else {
          lastBackupSignature_ = sig;
          report.backupUploaded = true;
          backupFailures_ = 0;
          backupRetryAt_ = 0;
        }
      } else {
        // Nothing new to upload. It stays due, but comparing means exporting
        // everything, so an idle app must not do that every tick.
        backupRetryAt_ = t + kBackupRetryBaseMs;
      }
    }
  } catch (const std::exception& e) {
    if (!report.error) report.error = e.what();
  } catch (...) {
    if (!report.error) report.error = "push error";
  }
  return report;
}

void PushEngine::start() {
  if (thread_.joinable()) return;
  stopped_.store(false);
  cancelUploads_.store(false);
  {
    std::lock_guard<std::mutex> lock(threadMutex_);
    threadStop_ = false;
    forcePending_ = false;
  }
  thread_ = std::thread([this] {
    // Flush once on start so the leaderboards are current right after login.
    const FlushReport first = flush(true);
    if (first.error) std::fprintf(stderr, "[sync] push failed (backup due: %d): %s\n", first.backupDue ? 1 : 0, first.error->c_str());
    else if (first.backupUploaded) std::fprintf(stderr, "[sync] snapshot backed up\n");
    std::unique_lock<std::mutex> lock(threadMutex_);
    for (;;) {
      bool woke = cv_.wait_for(lock, std::chrono::milliseconds(options_.tickMs), [this] { return threadStop_ || forcePending_; });
      if (threadStop_) return;
      bool force = woke && forcePending_;
      forcePending_ = false;
      lock.unlock();
      const FlushReport r = flush(force);
      if (r.error) std::fprintf(stderr, "[sync] push failed (backup due: %d): %s\n", r.backupDue ? 1 : 0, r.error->c_str());
      else if (r.backupUploaded) std::fprintf(stderr, "[sync] snapshot backed up\n");
      lock.lock();
    }
  });
}

void PushEngine::stop() {
  stopped_.store(true);
  cancelUploads_.store(true);  // don't hold up quitting behind a snapshot upload
  {
    std::lock_guard<std::mutex> lock(threadMutex_);
    threadStop_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void PushEngine::onWindowHidden() {
  if (thread_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(threadMutex_);
      forcePending_ = true;
    }
    cv_.notify_all();
  } else {
    flush(true);
  }
}

// Quitting sends the small leaderboard rows only; the snapshot waits for the next launch.
void PushEngine::onQuit() { flushImpl(true, false); }

// ---- Login reconcile ----

LoginResult completeLogin(SupabaseClient& client, KeyValueStore& kv, const std::string& userId, const LoginHooks& hooks,
                          Clock nowFn) {
  auto now = [&] { return nowFn ? nowFn() : core::nowMs(); };
  LoginResult result;

  shiba::AuthState before = hooks.getAuthState ? hooks.getAuthState() : shiba::AuthState{};
  // The guest pool is shared by every account on this machine, so it may be
  // adopted exactly once. Only a guest folder can be adopted: when an account's
  // session expired, its folder stays active behind the login screen, and that
  // data belongs to it, not to whichever account signs in next.
  const bool guestDataAvailable = before.mode == shiba::AuthMode::Guest && !before.guestDataClaimedBy.has_value();
  std::optional<nlohmann::json> guestBundle;
  if (guestDataAvailable && hooks.getBundle) guestBundle = hooks.getBundle();  // current folder = guest

  if (hooks.setAccountIdentity) hooks.setAccountIdentity(userId);
  nlohmann::json accountBundle = hooks.getBundle ? hooks.getBundle() : nlohmann::json::object();

  auto adoptGuestData = [&](const nlohmann::json& bundle) {
    if (hooks.restoreBundle) hooks.restoreBundle(bundle);
    if (hooks.claimGuestData) hooks.claimGuestData(userId);
  };
  auto push = [&](const nlohmann::json& bundle) {
    auto err = pushRemote(client, kv, userId, bundle, now());
    result.pushed = !err.has_value();
    result.pushError = err;  // offline: the push engine will retry
  };

  // LOCAL-FIRST: data this machine already has for the account is
  // authoritative. NEVER overwrite it with the cloud copy.
  if (bundleHasData(accountBundle)) {
    result.outcome = LoginOutcome::LocalDataKept;
    return result;
  }

  PullResult pulled = pullRemote(client, userId);
  result.pullFailed = pulled.error.has_value();
  if (!result.pullFailed && pulled.remote && bundleHasData(pulled.remote->bundle)) {
    // Existing account: restore its cloud data onto this fresh machine.
    if (hooks.restoreBundle) hooks.restoreBundle(pulled.remote->bundle);
    result.outcome = LoginOutcome::RestoredFromCloud;
  } else if (guestBundle && bundleHasData(*guestBundle)) {
    // Empty account + an unclaimed guest pool: ALWAYS ask, including when the
    // cloud was unreachable. Declining leaves the account empty.
    const bool wantsUpload = hooks.askUpload ? hooks.askUpload() : false;
    if (wantsUpload) adoptGuestData(*guestBundle);
    result.outcome = wantsUpload ? LoginOutcome::AdoptedGuestData : LoginOutcome::DeclinedGuestData;
    push(wantsUpload && hooks.getBundle ? hooks.getBundle() : accountBundle);
  } else {
    result.outcome = LoginOutcome::StartedEmpty;
    push(accountBundle);
  }
  return result;
}

}  // namespace shiba::net
