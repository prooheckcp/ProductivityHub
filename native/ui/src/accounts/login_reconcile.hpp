// The login reconcile of AuthContext.tsx completeLogin(), on core's DataBundle,
// with the data-loss fix the net agent flagged:
//
//   TS: when the cloud pull fails (offline, HTTP 5xx, any error) and the
//   account folder on this machine is empty, completeLogin still pushes the
//   (empty, or guest-seeded) local bundle with an upsert. That overwrites a
//   cloud copy that may hold the account's whole history. The push engine then
//   repeats the same mistake on its first backup tick (a fresh machine has no
//   last-backup time, so the backup is due at once).
//
//   Here: a failed pull NEVER leads to a push. The account is marked
//   "pull pending" in its sync bookkeeping, and every upload (snapshot and
//   leaderboard rows) is held back until a later pull succeeds. When it does,
//   a cloud copy with data is restored (restoreSyncedBundle backs the local
//   folder up first), and only then do uploads resume.
//
// Pure of UI and platform code so it can be tested against a mock server.
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"
#include "shiba/net/interfaces.hpp"
#include "shiba/net/supabase.hpp"
#include "shiba/net/sync.hpp"

namespace shiba::ui::accounts {

struct AccountLoginHooks {
  std::function<shiba::AuthState()> getAuthState;
  // The active folder's bundle (guest before setAccountIdentity, account after).
  std::function<shiba::DataBundle()> getActiveBundle;
  // auth.setIdentity('account', userId, true): switches the active folder.
  std::function<void(const std::string& userId)> setAccountIdentity;
  // data.restoreBundle(remote) into the active (account) folder: backup first,
  // restore with skipSettings, then the synced settings (core restoreSyncedBundle).
  std::function<bool(const nlohmann::json& remoteBundle)> restoreRemote;
  // restoreBundle(guestBundle) + claimGuestData(userId) (StoreContext::adoptGuestData).
  std::function<bool(const std::string& userId, const shiba::DataBundle& guestBundle)> adoptGuestData;
  // The "upload local data?" prompt; blocks the calling worker until answered.
  std::function<bool()> askUpload;
  // DataBundle -> JSON with the TypeScript keys (core bundleToJson).
  std::function<nlohmann::json(const shiba::DataBundle&)> toJson;
};

struct AccountLoginResult {
  net::LoginOutcome outcome = net::LoginOutcome::LocalDataKept;
  bool pullFailed = false;
  bool pushed = false;
  bool pullPending = false;  // uploads held back until a pull succeeds
  std::optional<std::string> pushError;
  std::optional<std::string> pullError;
};

AccountLoginResult reconcileLogin(net::SupabaseClient& client, net::KeyValueStore& kv, const std::string& userId,
                                  const AccountLoginHooks& hooks, net::Clock now = {});

// ---- "pull pending" bookkeeping (key `sync:pull-pending:<userId>`) ----

std::string pullPendingKey(const std::string& userId);
bool isPullPending(net::KeyValueStore& kv, const std::string& userId);
void setPullPending(net::KeyValueStore& kv, const std::string& userId, bool pending);

enum class PendingPull {
  NotPending,    // nothing held back
  StillFailing,  // the pull failed again: keep holding uploads
  Resolved,      // pulled; the cloud copy (if it had data) was restored; uploads may resume
};

// Retries the pull for an account marked pending. On success a cloud copy with
// data is restored through `restoreRemote` and the mark is cleared. A restore
// that fails keeps the mark (nothing is uploaded over the cloud copy).
PendingPull resolvePendingPull(net::SupabaseClient& client, net::KeyValueStore& kv, const std::string& userId,
                               const std::function<bool(const nlohmann::json&)>& restoreRemote);

}  // namespace shiba::ui::accounts
