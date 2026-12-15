#include "login_reconcile.hpp"

#include "shiba/core/logic/sync_bundle.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::ui::accounts {

std::string pullPendingKey(const std::string& userId) { return "sync:pull-pending:" + userId; }

bool isPullPending(net::KeyValueStore& kv, const std::string& userId) {
  auto v = kv.getItem(pullPendingKey(userId));
  return v.has_value() && !v->empty() && *v != "0";
}

void setPullPending(net::KeyValueStore& kv, const std::string& userId, bool pending) {
  if (pending) kv.setItem(pullPendingKey(userId), "1");
  else kv.removeItem(pullPendingKey(userId));
}

AccountLoginResult reconcileLogin(net::SupabaseClient& client, net::KeyValueStore& kv, const std::string& userId,
                                  const AccountLoginHooks& hooks, net::Clock nowFn) {
  auto now = [&] { return nowFn ? nowFn() : core::nowMs(); };
  AccountLoginResult result;

  const shiba::AuthState before = hooks.getAuthState ? hooks.getAuthState() : shiba::AuthState{};
  // The guest pool is shared by every account on this machine, so it may be
  // adopted exactly once. Only a guest folder can be adopted: when an account's
  // session expired, its folder stays active behind the login screen, and that
  // data belongs to it, not to whichever account signs in next.
  const bool guestDataAvailable = before.mode == shiba::AuthMode::Guest && !before.guestDataClaimedBy.has_value();
  std::optional<shiba::DataBundle> guestBundle;
  if (guestDataAvailable && hooks.getActiveBundle) guestBundle = hooks.getActiveBundle();  // current folder = guest

  if (hooks.setAccountIdentity) hooks.setAccountIdentity(userId);
  const shiba::DataBundle accountBundle = hooks.getActiveBundle ? hooks.getActiveBundle() : shiba::DataBundle{};

  // LOCAL-FIRST: data this machine already has for the account is
  // authoritative. NEVER overwrite it with the cloud copy; the push engine
  // backs it up on its own schedule.
  if (core::bundleHasData(accountBundle)) {
    result.outcome = net::LoginOutcome::LocalDataKept;
    return result;
  }

  auto push = [&](const shiba::DataBundle& bundle) {
    if (!hooks.toJson) return;
    auto err = net::pushRemote(client, kv, userId, hooks.toJson(bundle), now());
    result.pushed = !err.has_value();
    result.pushError = err;  // offline: the push engine retries later
  };

  const net::PullResult pulled = net::pullRemote(client, userId);
  result.pullFailed = pulled.error.has_value();
  result.pullError = pulled.error;

  if (!result.pullFailed && pulled.remote && net::bundleHasData(pulled.remote->bundle)) {
    // Existing account: restore its cloud data onto this fresh machine.
    if (hooks.restoreRemote && !hooks.restoreRemote(pulled.remote->bundle)) {
      // The restore did not land: do not let anything upload over the cloud copy.
      setPullPending(kv, userId, true);
      result.pullPending = true;
    }
    result.outcome = net::LoginOutcome::RestoredFromCloud;
    return result;
  }

  if (guestBundle && core::bundleHasData(*guestBundle)) {
    // Empty account + an unclaimed guest pool: ALWAYS ask, including when the
    // cloud was unreachable. Declining leaves the account empty.
    const bool wantsUpload = hooks.askUpload ? hooks.askUpload() : false;
    if (wantsUpload && hooks.adoptGuestData) hooks.adoptGuestData(userId, *guestBundle);
    result.outcome = wantsUpload ? net::LoginOutcome::AdoptedGuestData : net::LoginOutcome::DeclinedGuestData;
  } else {
    result.outcome = net::LoginOutcome::StartedEmpty;
  }

  if (result.pullFailed) {
    // FIX: we do not know what the cloud holds. Pushing now (as the TS does)
    // could replace the account's real history with an empty or guest bundle.
    setPullPending(kv, userId, true);
    result.pullPending = true;
    return result;
  }
  // The pull succeeded and the cloud copy is empty (or missing): seed it.
  push(result.outcome == net::LoginOutcome::AdoptedGuestData && hooks.getActiveBundle ? hooks.getActiveBundle()
                                                                                       : accountBundle);
  return result;
}

PendingPull resolvePendingPull(net::SupabaseClient& client, net::KeyValueStore& kv, const std::string& userId,
                               const std::function<bool(const nlohmann::json&)>& restoreRemote) {
  if (!isPullPending(kv, userId)) return PendingPull::NotPending;
  const net::PullResult pulled = net::pullRemote(client, userId);
  if (pulled.error) return PendingPull::StillFailing;
  if (pulled.remote && net::bundleHasData(pulled.remote->bundle)) {
    // The cloud copy wins over whatever was recorded locally since the failed
    // pull: restoreSyncedBundle keeps a backup of the local folder first.
    if (!restoreRemote || !restoreRemote(pulled.remote->bundle)) return PendingPull::StillFailing;
  }
  setPullPending(kv, userId, false);
  return PendingPull::Resolved;
}

}  // namespace shiba::ui::accounts
