// The account-session state machine from src/renderer/src/auth/AuthContext.tsx
// (plan section 3.8). Rules ported exactly:
//  - An account already active on this machine renders immediately; the session
//    resolves in the background.
//  - A refresh that fails for a temporary reason (offline, HTTP 500-504, 520-530)
//    keeps the session, stays on the account's data, reports `reconnecting` and
//    retries every 60 s.
//  - A session the server rejects (invalid_grant, other 4xx) is cleared and the
//    status becomes NeedsAuth, but the account's data folder stays active.
//  - Only an explicit sign-out switches to guest. Nothing here deletes data.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "shiba/core/models.hpp"
#include "shiba/net/interfaces.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::net {

// AuthStatus in AuthContext.tsx.
enum class AuthStatus { Loading, NeedsAuth, Guest, Authenticated };

struct AuthSnapshot {
  AuthStatus status = AuthStatus::Loading;
  std::optional<AuthUser> user;  // set once the session is confirmed
  bool reconnecting = false;     // session pending: a temporary failure, retry scheduled
  std::optional<int64_t> nextRetryAt;
  std::optional<std::string> authError;
  bool signInOpen = false;       // the login screen was opened from inside the app
};

struct SignResult {
  std::optional<std::string> error;
  bool needsConfirmation = false;
};

struct AuthHooks {
  // window.api.auth.getState(): the identity from auth.json (core).
  std::function<shiba::AuthState()> getAuthState;
  // completeLogin(user) from AuthContext: switch to the account's folder and
  // reconcile local vs cloud. Wire it to net::completeLogin() in sync.hpp.
  std::function<void(const AuthUser&)> completeLogin;
  // window.api.auth.setIdentity('guest', null, skipLogin).
  std::function<void(bool skipLogin)> setGuestIdentity;
  // Called after every state change, from whichever thread made it.
  std::function<void(const AuthSnapshot&)> onChange;
};

struct AuthSessionOptions {
  Clock now;                    // default core::nowMs
  int64_t retryMs = 60 * 1000;  // SESSION_RETRY_MS
};

class AuthSessionManager {
 public:
  AuthSessionManager(std::shared_ptr<SupabaseClient> client, AuthHooks hooks, AuthSessionOptions options = {});
  ~AuthSessionManager();

  // One pass of AuthContext's resolve(). Blocks on the network.
  AuthSnapshot resolve();
  // Runs resolve() on a background thread now, then again every retryMs while
  // the session is pending. stop() (or the destructor) ends the thread.
  void start();
  void stop();

  AuthSnapshot snapshot() const;

  // Login-screen actions (block; call from a worker thread).
  SignResult signInWithPassword(const std::string& email, const std::string& password);
  SignResult signUp(const std::string& email, const std::string& password);
  SignResult signInWithOAuth(const std::string& provider, const OpenUrl& openUrl);
  // shibatrack://auth-callback?code=... forwarded by the platform URL handler.
  void handleDeepLink(const std::string& url);
  void openSignIn();
  void closeSignIn();
  void continueAsGuest();
  void signOut();

 private:
  void completeLoginInternal(const AuthUser& user);
  template <class F>
  void update(F&& mutate);
  int64_t now() const;

  std::shared_ptr<SupabaseClient> client_;
  AuthHooks hooks_;
  AuthSessionOptions options_;

  mutable std::mutex mutex_;
  AuthSnapshot state_;

  std::mutex threadMutex_;
  std::condition_variable cv_;
  std::thread thread_;
  bool stopping_ = false;
};

}  // namespace shiba::net
