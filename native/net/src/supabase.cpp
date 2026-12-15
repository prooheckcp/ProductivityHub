#include "shiba/net/supabase.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#include "shiba/core/time_util.hpp"
#include "shiba/net/encoding.hpp"

namespace shiba::net {

namespace {

// auth-js lib/constants.ts
constexpr int64_t kAutoRefreshTickDurationMs = 30 * 1000;
constexpr int64_t kExpiryMarginMs = 3 * kAutoRefreshTickDurationMs;            // EXPIRY_MARGIN_MS
constexpr int64_t kRefreshFailureCooldownMs = 2 * kAutoRefreshTickDurationMs;  // REFRESH_FAILURE_COOLDOWN_MS
constexpr const char* kApiVersionHeader = "X-Supabase-Api-Version";
constexpr const char* kApiVersion = "2024-01-01";
constexpr const char* kClientInfo = "supabase-js-native/2.110.7";

std::string str(const nlohmann::json& j, const char* key) {
  if (j.is_object()) {
    auto it = j.find(key);
    if (it != j.end() && it->is_string()) return it->get<std::string>();
  }
  return {};
}

bool hasString(const nlohmann::json& j, const char* key) {
  if (!j.is_object()) return false;
  auto it = j.find(key);
  return it != j.end() && it->is_string();
}

// _getErrorMessage(): msg, message, error_description, error, else JSON.
std::string errorMessage(const nlohmann::json& data) {
  if (data.is_object()) {
    for (const char* k : {"msg", "message", "error_description", "error"})
      if (hasString(data, k)) return data[k].get<std::string>();
  }
  return data.dump();
}

AuthUser parseUser(const nlohmann::json& u) {
  AuthUser user;
  user.raw = u;
  user.id = str(u, "id");
  if (hasString(u, "email")) user.email = u["email"].get<std::string>();
  return user;
}

// "2024-01-01" style header -> comparable string; returns empty when malformed.
bool apiVersionAtLeast2024(const std::optional<std::string>& v) {
  if (!v || v->size() != 10) return false;
  const std::string& s = *v;
  if (s[0] != '2' || s[4] != '-' || s[7] != '-') return false;
  return s >= std::string(kApiVersion);
}

std::string trimTrailingSlash(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}

std::string defaultStorageKey(const std::string& url) {
  // `sb-${new URL(url).hostname.split('.')[0]}-auth-token`
  std::string host = url;
  auto scheme = host.find("://");
  if (scheme != std::string::npos) host = host.substr(scheme + 3);
  auto slash = host.find_first_of("/?#");
  if (slash != std::string::npos) host = host.substr(0, slash);
  auto at = host.rfind('@');
  if (at != std::string::npos) host = host.substr(at + 1);
  if (!host.empty() && host[0] == '[') {
    auto close = host.find(']');
    host = host.substr(0, close == std::string::npos ? host.size() : close + 1);
  } else {
    auto colon = host.find(':');
    if (colon != std::string::npos) host = host.substr(0, colon);
  }
  auto dot = host.find('.');
  return "sb-" + host.substr(0, dot) + "-auth-token";
}

// postgrest-js select(): strips whitespace outside double quotes.
std::string cleanColumns(const std::string& columns) {
  std::string out;
  bool quoted = false;
  for (char c : columns) {
    if ((c == ' ' || c == '\n' || c == '\t' || c == '\r') && !quoted) continue;
    if (c == '"') quoted = !quoted;
    out.push_back(c);
  }
  return out;
}

std::string pkceVerifier() {
  // generatePKCEVerifier(): 56 random uint32, each rendered by dec2hex() as its
  // last two hex digits -> 112 lowercase hex characters.
  static const char hex[] = "0123456789abcdef";
  std::string bytes = randomBytes(56);
  std::string out;
  out.reserve(112);
  for (unsigned char b : bytes) {
    out.push_back(hex[b >> 4]);
    out.push_back(hex[b & 15]);
  }
  return out;
}

}  // namespace

bool isRetryableStatus(int status) {
  return (status >= 500 && status <= 504) || (status >= 520 && status <= 530);
}

SupabaseClient::SupabaseClient(SupabaseConfig config, std::shared_ptr<HttpClient> http,
                               std::shared_ptr<KeyValueStore> sessionStorage, SupabaseOptions options)
    : config_(std::move(config)), http_(std::move(http)), storage_(std::move(sessionStorage)), options_(std::move(options)) {
  config_.url = trimTrailingSlash(config_.url);
  storageKey_ = config_.storageKey.empty() ? defaultStorageKey(config_.url) : config_.storageKey;
  if (!storage_) storage_ = std::make_shared<MemoryKeyValueStore>();
  if (!http_) http_ = std::make_shared<HttpClient>();
}

int64_t SupabaseClient::now() const { return options_.now ? options_.now() : core::nowMs(); }

HttpRequest SupabaseClient::authRequest(HttpMethod method, const std::string& pathAndQuery) const {
  HttpRequest req(method, config_.url + "/auth/v1" + pathAndQuery);
  req.timeoutMs = options_.requestTimeoutMs;
  req.header("X-Client-Info", kClientInfo);
  req.header("apikey", config_.anonKey);
  req.header("Authorization", "Bearer " + config_.anonKey);
  req.header(kApiVersionHeader, kApiVersion);
  if (method != HttpMethod::Get) req.header("Content-Type", "application/json;charset=UTF-8");
  return req;
}

// lib/fetch.ts handleError() + the JSON parse of a successful response.
std::optional<AuthError> SupabaseClient::classify(const HttpResponse& res, nlohmann::json* okBody) const {
  if (res.networkError()) return AuthError{AuthErrorKind::RetryableFetch, 0, "", res.error.empty() ? "fetch failed" : res.error};
  if (res.status >= 200 && res.status < 300) {
    if (!okBody) return std::nullopt;
    auto parsed = res.json();
    if (!parsed) {
      // result.json() threw: handleError(e) with a non-response -> retryable.
      return AuthError{AuthErrorKind::RetryableFetch, 0, "", "Invalid JSON response"};
    }
    *okBody = *parsed;
    return std::nullopt;
  }
  if (isRetryableStatus(res.status)) {
    auto parsed = res.json();
    return AuthError{AuthErrorKind::RetryableFetch, res.status, "",
                     parsed ? errorMessage(*parsed) : (res.body.empty() ? std::string("{}") : res.body)};
  }
  auto data = res.json();
  if (!data) return AuthError{AuthErrorKind::InvalidResponse, res.status, "", "Unexpected response from the auth server"};

  std::string code;
  if (apiVersionAtLeast2024(res.header(kApiVersionHeader)) && hasString(*data, "code")) code = (*data)["code"].get<std::string>();
  else if (hasString(*data, "error_code")) code = (*data)["error_code"].get<std::string>();

  if (code == "session_not_found") return AuthError{AuthErrorKind::SessionMissing, res.status, code, "Auth session missing!"};
  // Legacy GoTrue answers carry the OAuth error in `error` (e.g. invalid_grant).
  if (code.empty() && hasString(*data, "error")) code = (*data)["error"].get<std::string>();
  return AuthError{AuthErrorKind::Api, res.status ? res.status : 500, code, errorMessage(*data)};
}

// _sessionResponse()
std::optional<Session> SupabaseClient::parseSession(const nlohmann::json& data) const {
  if (!data.is_object()) return std::nullopt;
  auto has = [&](const char* k) { return data.contains(k) && !data[k].is_null(); };
  if (!(hasString(data, "access_token") && hasString(data, "refresh_token") && has("expires_in"))) return std::nullopt;
  Session s;
  s.raw = data;
  if (!has("expires_at")) {
    int64_t expiresIn = data["expires_in"].is_number() ? data["expires_in"].get<int64_t>() : 0;
    s.raw["expires_at"] = static_cast<int64_t>(std::llround(static_cast<double>(now()) / 1000.0)) + expiresIn;
  }
  s.accessToken = s.raw["access_token"].get<std::string>();
  s.refreshToken = s.raw["refresh_token"].get<std::string>();
  s.tokenType = str(s.raw, "token_type");
  s.expiresIn = s.raw["expires_in"].is_number() ? s.raw["expires_in"].get<int64_t>() : 0;
  s.expiresAt = s.raw["expires_at"].is_number() ? s.raw["expires_at"].get<int64_t>() : 0;
  if (s.raw.contains("user") && s.raw["user"].is_object()) s.user = parseUser(s.raw["user"]);
  return s;
}

void SupabaseClient::saveSession(const Session& s) { storage_->setItem(storageKey_, s.raw.dump()); }

void SupabaseClient::removeSession() {
  lastRefreshFailure_.reset();
  storage_->removeItem(storageKey_);
  storage_->removeItem(storageKey_ + "-code-verifier");
  storage_->removeItem(storageKey_ + "-user");
}

std::optional<Session> SupabaseClient::loadStored() {
  auto raw = storage_->getItem(storageKey_);
  if (!raw) return std::nullopt;
  auto j = nlohmann::json::parse(*raw, nullptr, false);
  // _isValidSession(): access_token, refresh_token and expires_at present.
  if (!j.is_object() || !j.contains("access_token") || !j.contains("refresh_token") || !j.contains("expires_at"))
    return std::nullopt;
  Session s;
  s.raw = j;
  s.accessToken = str(j, "access_token");
  s.refreshToken = str(j, "refresh_token");
  s.tokenType = str(j, "token_type");
  s.expiresIn = j.contains("expires_in") && j["expires_in"].is_number() ? j["expires_in"].get<int64_t>() : 0;
  s.expiresAt = j["expires_at"].is_number() ? j["expires_at"].get<int64_t>() : 0;
  if (j.contains("user") && j["user"].is_object()) s.user = parseUser(j["user"]);
  return s;
}

std::optional<Session> SupabaseClient::storedSession() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return loadStored();
}

// ---- OAuth / PKCE ----

std::string SupabaseClient::getOAuthSignInUrl(const std::string& provider, const std::string& redirectTo) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  // getCodeChallengeAndMethod(): store the verifier, send its S256 challenge.
  std::string verifier = pkceVerifier();
  storage_->setItem(storageKey_ + "-code-verifier", verifier);
  std::string challenge = base64UrlEncode(sha256Bytes(verifier));
  // _getUrlForProvider(), with skipBrowserRedirect: true as AuthContext passes it.
  std::string url = config_.url + "/auth/v1/authorize?provider=" + encodeURIComponent(provider);
  if (!redirectTo.empty()) url += "&redirect_to=" + encodeURIComponent(redirectTo);
  url += "&" + formEncode({{"code_challenge", encodeURIComponent(challenge)}, {"code_challenge_method", "s256"}});
  url += "&skip_http_redirect=true";
  return url;
}

SessionResult SupabaseClient::exchangeCodeForSession(const std::string& authCode) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto item = storage_->getItem(storageKey_ + "-code-verifier").value_or("");
  std::string verifier = item.substr(0, item.find('/'));
  if (verifier.empty()) {
    storage_->removeItem(storageKey_ + "-code-verifier");
    return {std::nullopt, AuthError{AuthErrorKind::PkceVerifierMissing, 400, "pkce_code_verifier_not_found",
                                    "PKCE code verifier not found in storage. This can happen if the auth flow was "
                                    "initiated in a different browser or device, or if the storage was cleared."}};
  }
  HttpRequest req = authRequest(HttpMethod::Post, "/token?grant_type=pkce");
  req.body = nlohmann::json{{"auth_code", authCode}, {"code_verifier", verifier}}.dump();
  HttpResponse res = http_->send(req);
  storage_->removeItem(storageKey_ + "-code-verifier");
  nlohmann::json body;
  if (auto err = classify(res, &body)) return {std::nullopt, err};
  auto session = parseSession(body);
  if (!session || session->user.id.empty())
    return {std::nullopt, AuthError{AuthErrorKind::InvalidResponse, 500, "", "Auth session or user missing"}};
  saveSession(*session);
  return {session, std::nullopt};
}

SessionResult SupabaseClient::signInWithPassword(const std::string& email, const std::string& password) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  HttpRequest req = authRequest(HttpMethod::Post, "/token?grant_type=password");
  req.body = nlohmann::json{{"email", email}, {"password", password}, {"gotrue_meta_security", nlohmann::json::object()}}.dump();
  HttpResponse res = http_->send(req);
  nlohmann::json body;
  if (auto err = classify(res, &body)) return {std::nullopt, err};
  auto session = parseSession(body);
  if (!session) return {std::nullopt, AuthError{AuthErrorKind::InvalidResponse, 500, "", "Auth session or user missing"}};
  saveSession(*session);
  return {session, std::nullopt};
}

SignUpResult SupabaseClient::signUp(const std::string& email, const std::string& password) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  // PKCE flow: signUp also sends a code challenge (for the confirmation link).
  std::string verifier = pkceVerifier();
  storage_->setItem(storageKey_ + "-code-verifier", verifier);
  HttpRequest req = authRequest(HttpMethod::Post, "/signup");
  req.body = nlohmann::json{{"email", email},
                            {"password", password},
                            {"gotrue_meta_security", nlohmann::json::object()},
                            {"code_challenge", base64UrlEncode(sha256Bytes(verifier))},
                            {"code_challenge_method", "s256"}}
                 .dump();
  HttpResponse res = http_->send(req);
  nlohmann::json body;
  SignUpResult out;
  if (auto err = classify(res, &body)) {
    storage_->removeItem(storageKey_ + "-code-verifier");
    out.error = err;
    return out;
  }
  out.session = parseSession(body);
  if (body.contains("user") && body["user"].is_object()) out.user = parseUser(body["user"]);
  else if (hasString(body, "id")) out.user = parseUser(body);
  if (out.session) saveSession(*out.session);
  return out;
}

// ---- Session load / refresh ----

// _refreshAccessToken(): retries retryable failures with 200, 400, 800... ms
// backoff while the next attempt still fits in one auto-refresh tick (30 s).
SessionResult SupabaseClient::refreshAccessToken(const std::string& refreshToken) {
  const int64_t startedAt = now();
  for (int attempt = 0;; ++attempt) {
    if (attempt > 0) {
      int64_t delay = 200LL << (attempt - 1);
      if (options_.sleep) options_.sleep(delay);
      else std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }
    HttpRequest req = authRequest(HttpMethod::Post, "/token?grant_type=refresh_token");
    req.body = nlohmann::json{{"refresh_token", refreshToken}}.dump();
    HttpResponse res = http_->send(req);
    nlohmann::json body;
    auto err = classify(res, &body);
    if (!err) {
      auto session = parseSession(body);
      if (!session) return {std::nullopt, AuthError{AuthErrorKind::SessionMissing, 400, "", "Auth session missing!"}};
      return {session, std::nullopt};
    }
    int64_t nextBackOff = 200LL << attempt;
    if (!(err->retryable() && now() + nextBackOff - startedAt < kAutoRefreshTickDurationMs)) return {std::nullopt, err};
  }
}

// _callRefreshToken()
SessionResult SupabaseClient::callRefreshToken(const std::string& refreshToken) {
  if (refreshToken.empty()) return {std::nullopt, AuthError{AuthErrorKind::SessionMissing, 400, "", "Auth session missing!"}};
  if (lastRefreshFailure_ && lastRefreshFailure_->refreshToken == refreshToken && now() < lastRefreshFailure_->expiresAt)
    return lastRefreshFailure_->result;

  SessionResult r = refreshAccessToken(refreshToken);
  if (r.session) {
    saveSession(*r.session);
    lastRefreshFailure_.reset();
    return r;
  }
  if (r.error && !r.error->retryable()) {
    // Proactive vs reactive: a refresh fired while the access token is still
    // valid keeps the session until its real expiry. Only an expired access
    // token plus a rejected refresh token means the session is dead.
    auto stored = loadStored();
    bool accessTokenStillValid = stored && stored->expiresAt && stored->expiresAt * 1000 > now();
    if (!accessTokenStillValid) removeSession();
  }
  lastRefreshFailure_ = RefreshFailure{refreshToken, r, now() + kRefreshFailureCooldownMs};
  return r;
}

// __loadSession()
SessionResult SupabaseClient::loadSessionLocked() {
  auto raw = storage_->getItem(storageKey_);
  if (!raw) return {};
  auto current = loadStored();
  if (!current) {
    removeSession();
    return {};
  }
  bool hasExpired = current->expiresAt ? current->expiresAt * 1000 - now() < kExpiryMarginMs : false;
  if (!hasExpired) return {current, std::nullopt};

  SessionResult r = callRefreshToken(current->refreshToken);
  if (r.error) {
    bool accessTokenStillValid = current->expiresAt && current->expiresAt * 1000 > now();
    if (accessTokenStillValid && loadStored()) return {current, std::nullopt};
    return {std::nullopt, r.error};
  }
  return r;
}

SessionResult SupabaseClient::getSession() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return loadSessionLocked();
}

SessionResult SupabaseClient::refreshSession() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto current = loadStored();
  if (!current) return {std::nullopt, AuthError{AuthErrorKind::SessionMissing, 400, "", "Auth session missing!"}};
  lastRefreshFailure_.reset();
  return callRefreshToken(current->refreshToken);
}

UserResult SupabaseClient::getUser() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  SessionResult s = loadSessionLocked();
  if (s.error) return {std::nullopt, s.error};
  if (!s.session) return {std::nullopt, AuthError{AuthErrorKind::SessionMissing, 400, "", "Auth session missing!"}};
  HttpRequest req = authRequest(HttpMethod::Get, "/user");
  req.header("Authorization", "Bearer " + s.session->accessToken);
  HttpResponse res = http_->send(req);
  nlohmann::json body;
  if (auto err = classify(res, &body)) {
    if (err->kind == AuthErrorKind::SessionMissing) removeSession();
    return {std::nullopt, err};
  }
  const nlohmann::json& u = body.contains("user") && body["user"].is_object() ? body["user"] : body;
  return {parseUser(u), std::nullopt};
}

std::optional<AuthError> SupabaseClient::signOut() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  // Deviation from auth-js: when the session cannot be loaded (offline refresh)
  // auth-js returns the error and keeps the session. An explicit sign-out must
  // always end the session on this machine, so the local copy goes regardless.
  auto stored = loadStored();
  std::optional<AuthError> result;
  if (stored && !stored->accessToken.empty()) {
    HttpRequest req = authRequest(HttpMethod::Post, "/logout?scope=global");
    req.header("Authorization", "Bearer " + stored->accessToken);
    HttpResponse res = http_->send(req);
    if (auto err = classify(res, nullptr)) {
      // 401/403/404 and a missing session all mean "already signed out".
      bool ignorable = (err->kind == AuthErrorKind::Api && (err->status == 401 || err->status == 403 || err->status == 404)) ||
                       err->kind == AuthErrorKind::SessionMissing;
      if (!ignorable) result = err;
    }
  }
  removeSession();
  return result;
}

// ---- Data requests ----

std::string SupabaseClient::accessTokenForRequest() {
  SessionResult s = getSession();
  return s.session ? s.session->accessToken : config_.anonKey;
}

HttpRequest SupabaseClient::dataRequest(HttpMethod method, const std::string& url) {
  HttpRequest req(method, url);
  req.timeoutMs = options_.requestTimeoutMs;
  req.header("X-Client-Info", kClientInfo);
  req.header("apikey", config_.anonKey);
  req.header("Authorization", "Bearer " + accessTokenForRequest());
  return req;
}

RestResult SupabaseClient::runRest(HttpRequest req, bool maybeSingle) {
  if (req.method != HttpMethod::Get && req.method != HttpMethod::Head) req.header("Content-Type", "application/json");
  HttpResponse res = http_->send(req);
  RestResult out;
  out.status = res.status;
  if (res.networkError()) {
    out.error = RestError{0, "", "TypeError: fetch failed", res.error, "", true};
    return out;
  }
  if (res.status >= 200 && res.status < 300) {
    if (!res.body.empty()) {
      auto parsed = res.json();
      if (!parsed) {
        out.error = RestError{res.status, "", res.body, "", "", false};
        return out;
      }
      out.data = *parsed;
    }
    if (maybeSingle && out.data.is_array()) {
      if (out.data.size() > 1) {
        out.error = RestError{406, "PGRST116", "JSON object requested, multiple (or no) rows returned",
                              "Results contain " + std::to_string(out.data.size()) +
                                  " rows, application/vnd.pgrst.object+json requires 1 row",
                              "", false};
        out.data = nullptr;
        out.status = 406;
      } else if (out.data.size() == 1) {
        out.data = nlohmann::json(out.data[0]);
      } else {
        out.data = nullptr;
      }
    }
    return out;
  }
  auto parsed = res.json();
  if (parsed && parsed->is_array() && res.status == 404) {
    out.data = nlohmann::json::array();
    out.status = 200;
    return out;
  }
  if (!parsed && res.status == 404 && res.body.empty()) {
    out.status = 204;
    return out;
  }
  RestError e;
  e.status = res.status;
  if (parsed && parsed->is_object()) {
    e.code = str(*parsed, "code");
    e.message = str(*parsed, "message");
    e.details = str(*parsed, "details");
    e.hint = str(*parsed, "hint");
  } else {
    e.message = res.body;
  }
  out.error = e;
  return out;
}

RestResult SupabaseClient::select(const std::string& table, const std::string& columns, const Filters& eq,
                                  bool maybeSingle) {
  std::vector<std::pair<std::string, std::string>> params{{"select", cleanColumns(columns)}};
  for (const auto& [col, value] : eq) params.emplace_back(col, "eq." + value);
  std::string url = config_.url + "/rest/v1/" + table + "?" + formEncode(params);
  return runRest(dataRequest(HttpMethod::Get, url), maybeSingle);
}

RestResult SupabaseClient::upsert(const std::string& table, const nlohmann::json& values, const std::string& onConflict) {
  return upsert(table, values, onConflict, 0, nullptr);
}

RestResult SupabaseClient::upsert(const std::string& table, const nlohmann::json& values, const std::string& onConflict,
                                  long timeoutMs, const std::atomic<bool>* cancel) {
  std::vector<std::pair<std::string, std::string>> params;
  if (!onConflict.empty()) params.emplace_back("on_conflict", onConflict);
  if (values.is_array()) {
    // postgrest-js: `columns` lists every key used by any row, in first-seen order.
    std::vector<std::string> cols;
    for (const auto& row : values) {
      if (!row.is_object()) continue;
      for (auto it = row.begin(); it != row.end(); ++it) {
        if (std::find(cols.begin(), cols.end(), it.key()) == cols.end()) cols.push_back(it.key());
      }
    }
    if (!cols.empty()) {
      std::string joined;
      for (const auto& c : cols) joined += (joined.empty() ? "\"" : ",\"") + c + "\"";
      params.emplace_back("columns", joined);
    }
  }
  std::string url = config_.url + "/rest/v1/" + table + (params.empty() ? "" : "?" + formEncode(params));
  HttpRequest req = dataRequest(HttpMethod::Post, url);
  req.header("Prefer", "resolution=merge-duplicates");
  if (timeoutMs > 0) req.timeoutMs = timeoutMs;
  req.cancel = cancel;
  req.body = values.dump();
  return runRest(std::move(req), false);
}

RestResult SupabaseClient::rpc(const std::string& fn, const nlohmann::json& args) {
  HttpRequest req = dataRequest(HttpMethod::Post, config_.url + "/rest/v1/rpc/" + fn);
  req.body = args.dump();
  return runRest(std::move(req), false);
}

// ---- Storage ----

StorageResult SupabaseClient::uploadObject(const std::string& bucket, const std::string& path, const std::string& bytes,
                                           const std::string& contentType, bool upsert) {
  std::string clean = path;
  while (!clean.empty() && clean.front() == '/') clean.erase(clean.begin());
  HttpRequest req = dataRequest(HttpMethod::Post, config_.url + "/storage/v1/object/" + bucket + "/" + clean);
  req.header("x-upsert", upsert ? "true" : "false");
  req.header("cache-control", "max-age=3600");
  req.header("content-type", contentType.empty() ? "text/plain;charset=UTF-8" : contentType);
  req.body = bytes;
  HttpResponse res = http_->send(req);
  StorageResult out;
  out.status = res.status;
  if (res.networkError()) {
    out.error = res.error;
    return out;
  }
  auto parsed = res.json();
  if (!res.ok()) {
    std::string msg;
    if (parsed && parsed->is_object()) {
      msg = str(*parsed, "message");
      if (msg.empty()) msg = str(*parsed, "error");
    }
    out.error = msg.empty() ? (res.body.empty() ? "Upload failed (" + std::to_string(res.status) + ")" : res.body) : msg;
    return out;
  }
  out.key = parsed ? str(*parsed, "Key") : std::string();
  if (out.key.empty()) out.key = bucket + "/" + clean;
  return out;
}

std::string SupabaseClient::publicUrl(const std::string& bucket, const std::string& path) const {
  std::string clean = path;
  while (!clean.empty() && clean.front() == '/') clean.erase(clean.begin());
  return config_.url + "/storage/v1/object/public/" + bucket + "/" + clean;
}

HttpResponse SupabaseClient::download(const std::string& url) {
  HttpRequest req(HttpMethod::Get, url);
  req.timeoutMs = options_.requestTimeoutMs;
  return http_->send(req);
}

// ---- Edge functions (functions-js invoke) ----

FunctionResult SupabaseClient::invokeFunction(const std::string& name, const nlohmann::json& body) {
  HttpRequest req = dataRequest(HttpMethod::Post, config_.url + "/functions/v1/" + name);
  req.header("Content-Type", "application/json");
  req.body = body.dump();
  req.timeoutMs = std::max<long>(options_.requestTimeoutMs, 150000);  // edge functions can run long
  HttpResponse res = http_->send(req);
  FunctionResult out;
  out.status = res.status;
  out.body = res.body;
  if (res.networkError()) {
    out.fetchError = true;
    out.error = "Failed to send a request to the Edge Function";
    return out;
  }
  auto relay = res.header("x-relay-error");
  if (relay && *relay == "true") {
    out.error = "Relay Error invoking the Edge Function";
    return out;
  }
  if (!res.ok()) {
    out.error = "Edge Function returned a non-2xx status code";
    return out;
  }
  auto ct = res.header("content-type").value_or("text/plain");
  ct = ct.substr(0, ct.find(';'));
  if (ct == "application/json") {
    auto parsed = res.json();
    out.data = parsed ? *parsed : nlohmann::json();
  } else {
    out.data = res.body;
  }
  return out;
}

}  // namespace shiba::net
