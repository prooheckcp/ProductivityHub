#include "shiba/net/auth_session.hpp"

#include <chrono>

#include "shiba/core/time_util.hpp"
#include "shiba/net/encoding.hpp"

namespace shiba::net {

AuthSessionManager::AuthSessionManager(std::shared_ptr<SupabaseClient> client, AuthHooks hooks, AuthSessionOptions options)
    : client_(std::move(client)), hooks_(std::move(hooks)), options_(std::move(options)) {}

AuthSessionManager::~AuthSessionManager() { stop(); }

int64_t AuthSessionManager::now() const { return options_.now ? options_.now() : core::nowMs(); }

template <class F>
void AuthSessionManager::update(F&& mutate) {
  AuthSnapshot copy;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    mutate(state_);
    copy = state_;
  }
  if (hooks_.onChange) hooks_.onChange(copy);
}

AuthSnapshot AuthSessionManager::snapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

AuthSnapshot AuthSessionManager::resolve() {
  shiba::AuthState mainState = hooks_.getAuthState ? hooks_.getAuthState() : shiba::AuthState{};
  const bool isAccount = mainState.mode == shiba::AuthMode::Account;
  bool signInOpen = snapshot().signInOpen;

  // An account is already active on this machine: its data is local and
  // authoritative, so render it now. Refreshing an expired token can take ~40 s
  // to fail while Supabase is unreachable; that must not hold the window.
  if (isAccount && mainState.userId && !signInOpen) {
    update([](AuthSnapshot& s) { s.status = AuthStatus::Authenticated; });
  }

  SessionResult result = client_->getSession();
  signInOpen = snapshot().signInOpen;

  // The refresh failed for a transient reason. The session stays stored; that
  // is NOT a sign-out: stay on the account's data and keep retrying.
  if (!result.session && result.error && result.error->retryable() && isAccount) {
    const int64_t retryAt = now() + options_.retryMs;
    update([&](AuthSnapshot& s) {
      if (!s.signInOpen) s.status = AuthStatus::Authenticated;
      s.reconnecting = true;
      s.nextRetryAt = retryAt;
    });
    return snapshot();
  }

  update([](AuthSnapshot& s) {
    s.reconnecting = false;
    s.nextRetryAt.reset();
  });

  if (result.session) {
    const AuthUser& user = result.session->user;
    if (!isAccount || mainState.userId.value_or("") != user.id) {
      // Session exists but the identity folder isn't set up yet: full login.
      completeLoginInternal(user);
      return snapshot();
    }
    // Identity matches. Local data is authoritative: no pull/restore here.
    update([&](AuthSnapshot& s) {
      s.user = user;
      s.signInOpen = false;
      s.status = AuthStatus::Authenticated;
    });
    return snapshot();
  }

  if (isAccount) {
    // The session is gone for good. Ask the user to sign in again, but keep
    // this account's data folder active: the trackers keep recording into it.
    update([](AuthSnapshot& s) { s.status = AuthStatus::NeedsAuth; });
    return snapshot();
  }
  const bool guest = mainState.skipLogin && mainState.mode == shiba::AuthMode::Guest;
  update([&](AuthSnapshot& s) { s.status = guest ? AuthStatus::Guest : AuthStatus::NeedsAuth; });
  return snapshot();
}

void AuthSessionManager::start() {
  stop();
  {
    std::lock_guard<std::mutex> lock(threadMutex_);
    stopping_ = false;
  }
  thread_ = std::thread([this] {
    for (;;) {
      AuthSnapshot s = resolve();
      if (!s.reconnecting) return;
      std::unique_lock<std::mutex> lock(threadMutex_);
      if (cv_.wait_for(lock, std::chrono::milliseconds(options_.retryMs), [this] { return stopping_; })) return;
    }
  });
}

void AuthSessionManager::stop() {
  {
    std::lock_guard<std::mutex> lock(threadMutex_);
    stopping_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void AuthSessionManager::completeLoginInternal(const AuthUser& user) {
  if (hooks_.completeLogin) hooks_.completeLogin(user);
  update([&](AuthSnapshot& s) {
    s.user = user;
    s.authError.reset();
    s.signInOpen = false;
    s.reconnecting = false;
    s.nextRetryAt.reset();
    s.status = AuthStatus::Authenticated;
  });
}

SignResult AuthSessionManager::signInWithPassword(const std::string& email, const std::string& password) {
  update([](AuthSnapshot& s) { s.authError.reset(); });
  SessionResult r = client_->signInWithPassword(email, password);
  if (r.error) return {r.error->message};
  if (!r.session) return {"Sign-in failed."};
  completeLoginInternal(r.session->user);
  return {};
}

SignResult AuthSessionManager::signUp(const std::string& email, const std::string& password) {
  update([](AuthSnapshot& s) { s.authError.reset(); });
  SignUpResult r = client_->signUp(email, password);
  if (r.error) return {r.error->message};
  // Supabase obfuscates "email already registered" by returning a user with an
  // empty `identities` array and no session.
  if (r.user && r.user->raw.contains("identities") && r.user->raw["identities"].is_array() &&
      r.user->raw["identities"].empty())
    return {std::string("An account with this email already exists — try signing in instead.")};
  if (!r.session) return {std::nullopt, true};
  completeLoginInternal(r.session->user);
  return {};
}

SignResult AuthSessionManager::signInWithOAuth(const std::string& provider, const OpenUrl& openUrl) {
  update([](AuthSnapshot& s) { s.authError.reset(); });
  std::string url = client_->getOAuthSignInUrl(provider, kAuthRedirectUrl);
  if (openUrl) openUrl(url);
  // Completion happens asynchronously via handleDeepLink().
  return {};
}

void AuthSessionManager::handleDeepLink(const std::string& url) {
  std::string code;
  if (!queryParam(url, "code", code) || code.empty()) return;
  SessionResult r = client_->exchangeCodeForSession(code);
  if (r.error || !r.session) {
    std::string msg = r.error ? r.error->message : "Sign-in could not be completed. Please try again.";
    update([&](AuthSnapshot& s) { s.authError = msg; });
    return;
  }
  try {
    completeLoginInternal(r.session->user);
  } catch (const std::exception& e) {
    std::string msg = e.what();
    update([&](AuthSnapshot& s) { s.authError = msg.empty() ? "Sign-in failed." : msg; });
  }
}

void AuthSessionManager::openSignIn() {
  // Show the login screen without signing out or switching data folders.
  update([](AuthSnapshot& s) {
    s.authError.reset();
    s.signInOpen = true;
    s.status = AuthStatus::NeedsAuth;
  });
}

void AuthSessionManager::closeSignIn() {
  shiba::AuthState st = hooks_.getAuthState ? hooks_.getAuthState() : shiba::AuthState{};
  update([&](AuthSnapshot& s) {
    s.signInOpen = false;
    s.status = st.mode == shiba::AuthMode::Account ? AuthStatus::Authenticated : AuthStatus::Guest;
  });
}

void AuthSessionManager::continueAsGuest() {
  update([](AuthSnapshot& s) { s.signInOpen = false; });
  if (hooks_.setGuestIdentity) hooks_.setGuestIdentity(true);
  update([](AuthSnapshot& s) { s.status = AuthStatus::Guest; });
}

void AuthSessionManager::signOut() {
  client_->signOut();
  if (hooks_.setGuestIdentity) hooks_.setGuestIdentity(false);
  // The Electron app reloads the window here; the fresh resolve() lands on the
  // login screen (guest without skipLogin).
  update([](AuthSnapshot& s) {
    s.user.reset();
    s.reconnecting = false;
    s.nextRetryAt.reset();
    s.signInOpen = false;
    s.status = AuthStatus::NeedsAuth;
  });
}

}  // namespace shiba::net
