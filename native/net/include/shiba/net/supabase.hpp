// Minimal Supabase client: the part of supabase-js (auth-js 2.110, postgrest-js,
// storage-js, functions-js) the app uses. Port notes:
//  - Auth endpoints, the PKCE flow, refresh-with-backoff, the "retryable fetch
//    error" classification and the session-preservation rules follow
//    node_modules/@supabase/auth-js/src/GoTrueClient.ts and lib/fetch.ts.
//  - The session is stored through an injected KeyValueStore under the same key
//    and JSON shape supabase-js uses (`sb-<project-ref>-auth-token`), so the app
//    can back it with the platform secret store.
//  - Every method blocks; call them from a worker thread. All are thread-safe.
//  - Nothing throws; errors come back in the result structs.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/net/http.hpp"
#include "shiba/net/interfaces.hpp"

namespace shiba::net {

// The OAuth redirect the Electron app registers (AuthContext.tsx, authProtocol.ts).
// Note: `shibatrack://auth-callback`, not `shibatrack://auth/callback`.
inline constexpr const char* kAuthRedirectUrl = "shibatrack://auth-callback";

struct SupabaseConfig {
  std::string url;         // e.g. https://<ref>.supabase.co (trailing '/' is trimmed)
  std::string anonKey;
  std::string storageKey;  // empty = supabase-js default: "sb-<first host label>-auth-token"
  bool configured() const { return !url.empty() && !anonKey.empty(); }
};

struct AuthUser {
  std::string id;
  std::optional<std::string> email;
  nlohmann::json raw;  // the full GoTrue user object
};

struct Session {
  std::string accessToken;
  std::string refreshToken;
  std::string tokenType;
  int64_t expiresIn = 0;
  int64_t expiresAt = 0;  // seconds since the epoch, like supabase-js
  AuthUser user;
  nlohmann::json raw;  // exactly what is persisted
};

enum class AuthErrorKind {
  RetryableFetch,       // AuthRetryableFetchError: offline, or HTTP 500-504 / 520-530
  Api,                  // AuthApiError: the server rejected the request (4xx, invalid_grant, ...)
  SessionMissing,       // AuthSessionMissingError (incl. `session_not_found`)
  PkceVerifierMissing,  // AuthPKCECodeVerifierMissingError
  InvalidResponse,      // AuthUnknownError / AuthInvalidTokenResponseError
};

struct AuthError {
  AuthErrorKind kind = AuthErrorKind::Api;
  int status = 0;
  std::string code;
  std::string message;
  // isAuthRetryableFetchError(): the only kind that must keep the session.
  bool retryable() const { return kind == AuthErrorKind::RetryableFetch; }
};

struct SessionResult {
  std::optional<Session> session;
  std::optional<AuthError> error;
};

struct UserResult {
  std::optional<AuthUser> user;
  std::optional<AuthError> error;
};

struct SignUpResult {
  std::optional<AuthUser> user;
  std::optional<Session> session;
  std::optional<AuthError> error;
};

// PostgREST error body ({code, details, hint, message}); `network` when no
// response arrived at all.
struct RestError {
  int status = 0;
  std::string code;
  std::string message;
  std::string details;
  std::string hint;
  bool network = false;
};

struct RestResult {
  nlohmann::json data;  // null for an empty body (Prefer: return=minimal)
  std::optional<RestError> error;
  int status = 0;
  bool ok() const { return !error.has_value(); }
};

struct StorageResult {
  std::optional<std::string> error;
  std::string key;  // "<bucket>/<path>" on success
  int status = 0;
};

struct FunctionResult {
  nlohmann::json data;                // parsed JSON, or the body as a string
  std::optional<std::string> error;   // functions-js error message
  bool fetchError = false;            // FunctionsFetchError: nothing reached the function
  int status = 0;
  std::string body;                   // raw response body (error detail lives here)
};

struct SupabaseOptions {
  Clock now;      // default core::nowMs
  Sleeper sleep;  // default std::this_thread::sleep_for; used by refresh backoff
  long requestTimeoutMs = 30000;
};

// HTTP status codes auth-js treats as infrastructure failures (lib/fetch.ts).
bool isRetryableStatus(int status);

class SupabaseClient {
 public:
  SupabaseClient(SupabaseConfig config, std::shared_ptr<HttpClient> http, std::shared_ptr<KeyValueStore> sessionStorage,
                 SupabaseOptions options = {});

  bool configured() const { return config_.configured(); }
  const SupabaseConfig& config() const { return config_; }
  const std::string& storageKey() const { return storageKey_; }

  // ---- Auth ----
  // signInWithOAuth({provider, options: {skipBrowserRedirect: true, redirectTo}}):
  // builds the /authorize URL and stores a fresh PKCE verifier. Open it in the browser.
  std::string getOAuthSignInUrl(const std::string& provider, const std::string& redirectTo = kAuthRedirectUrl);
  // The browser comes back to shibatrack://auth-callback?code=...; pass the code.
  SessionResult exchangeCodeForSession(const std::string& authCode);
  SessionResult signInWithPassword(const std::string& email, const std::string& password);
  SignUpResult signUp(const std::string& email, const std::string& password);
  // getSession(): the stored session, refreshed first when it expires within 90 s.
  // On a retryable refresh failure the session stays stored but `session` is
  // empty and `error` is retryable. On a non-retryable failure the stored session
  // is removed unless its access token is still valid.
  SessionResult getSession();
  // Forces a refresh_token grant with the stored refresh token.
  SessionResult refreshSession();
  UserResult getUser();
  // Revokes the session server-side (best effort) and always removes it locally.
  std::optional<AuthError> signOut();
  // The persisted session without any network call or validation.
  std::optional<Session> storedSession();

  // ---- PostgREST ----
  using Filters = std::vector<std::pair<std::string, std::string>>;  // column -> value, as .eq()
  RestResult select(const std::string& table, const std::string& columns, const Filters& eq = {},
                    bool maybeSingle = false);
  // .upsert(values, {onConflict}): Prefer: resolution=merge-duplicates.
  RestResult upsert(const std::string& table, const nlohmann::json& values, const std::string& onConflict = "");
  // Same, with a per-request timeout and an optional abort flag (large snapshot uploads).
  RestResult upsert(const std::string& table, const nlohmann::json& values, const std::string& onConflict, long timeoutMs,
                    const std::atomic<bool>* cancel);
  RestResult rpc(const std::string& fn, const nlohmann::json& args = nlohmann::json::object());

  // ---- Storage ----
  StorageResult uploadObject(const std::string& bucket, const std::string& path, const std::string& bytes,
                             const std::string& contentType, bool upsert = true);
  std::string publicUrl(const std::string& bucket, const std::string& path) const;
  HttpResponse download(const std::string& url);

  // ---- Edge functions ----
  FunctionResult invokeFunction(const std::string& name, const nlohmann::json& body);

  // Access token for data requests: the session's, or the anon key (supabase-js fetchWithAuth).
  std::string accessTokenForRequest();

 private:
  int64_t now() const;
  HttpRequest authRequest(HttpMethod method, const std::string& pathAndQuery) const;
  HttpRequest dataRequest(HttpMethod method, const std::string& url);
  std::optional<AuthError> classify(const HttpResponse& res, nlohmann::json* okBody) const;
  std::optional<Session> parseSession(const nlohmann::json& data) const;
  void saveSession(const Session& s);
  void removeSession();
  std::optional<Session> loadStored();
  SessionResult callRefreshToken(const std::string& refreshToken);
  SessionResult refreshAccessToken(const std::string& refreshToken);
  SessionResult loadSessionLocked();
  RestResult runRest(HttpRequest req, bool maybeSingle);

  SupabaseConfig config_;
  std::string storageKey_;
  std::shared_ptr<HttpClient> http_;
  std::shared_ptr<KeyValueStore> storage_;
  SupabaseOptions options_;
  std::recursive_mutex mutex_;  // serialises session reads/refreshes like the auth-js lock

  struct RefreshFailure {
    std::string refreshToken;
    SessionResult result;
    int64_t expiresAt = 0;
  };
  std::optional<RefreshFailure> lastRefreshFailure_;
};

}  // namespace shiba::net
