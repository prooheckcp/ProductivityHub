#include "shiba/net/google_calendar.hpp"

#include <httplib.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
#include <thread>

#include "shiba/core/time_util.hpp"
#include "shiba/net/encoding.hpp"
#include "socket_options.hpp"

namespace shiba::net {

const char* const kGoogleAccessDeniedMessage =
    "Google blocked the sign-in. This usually means the OAuth client is still in \"Testing\" mode, which only admits "
    "accounts on its test-user list — open Audience in Google Cloud Console and press \"Publish app\", then try again. "
    "(If you cancelled the consent screen yourself, you can ignore this.)";

namespace {

constexpr const char* kTokenKey = "google-calendar-token";
constexpr const char* kCredentialsKey = "google-oauth-client";

// An error raised inside this module; caught at every public method.
struct GoogleError : std::runtime_error {
  int status;
  GoogleError(const std::string& m, int s = 0) : std::runtime_error(m), status(s) {}
};

std::optional<std::string> optStr(const nlohmann::json& j, const char* key) {
  if (!j.is_object()) return std::nullopt;
  auto it = j.find(key);
  if (it == j.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

std::string resultPage(const std::string& heading, const std::string& body) {
  return "<!doctype html>\n"
         "<html><head><meta charset=\"utf-8\"><title>Shiba Track</title>\n"
         "<style>\n"
         "  body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif; background: #f7f7f8;\n"
         "         color: #17171a; display: grid; place-items: center; height: 100vh; margin: 0; }\n"
         "  .card { background: #fff; padding: 2.5rem 3rem; border-radius: 18px; text-align: center;\n"
         "          box-shadow: 0 8px 24px rgba(15,15,20,.1); max-width: 26rem; }\n"
         "  h1 { font-size: 1.15rem; margin: 0 0 .5rem; }\n"
         "  p { color: #4b4b54; margin: 0; line-height: 1.5; font-size: .9rem; }\n"
         "</style></head>\n"
         "<body><div class=\"card\"><h1>" +
         heading + "</h1><p>" + body + "</p></div></body></html>";
}

// ---- colours (shared/calendarColors.ts) ----

struct PaletteEntry {
  const char* key;
  const char* hex;
};
constexpr PaletteEntry kPalette[] = {{"indigo", "#6366f1"}, {"violet", "#8b5cf6"}, {"blue", "#0ea5e9"},
                                     {"teal", "#14b8a6"},   {"green", "#16a34a"},  {"lime", "#65a30d"},
                                     {"amber", "#f59e0b"},  {"orange", "#f97316"}, {"red", "#e5484d"},
                                     {"pink", "#ec4899"},   {"slate", "#64748b"}};

bool parseHex(const std::string& in, int rgb[3]) {
  std::string s = trim(in);
  if (!s.empty() && s[0] == '#') s = s.substr(1);
  if (s.size() != 6) return false;
  for (char c : s)
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  long v = std::stol(s, nullptr, 16);
  rgb[0] = (v >> 16) & 255;
  rgb[1] = (v >> 8) & 255;
  rgb[2] = v & 255;
  return true;
}

}  // namespace

std::string nearestCalendarColor(const std::optional<std::string>& hex) {
  int target[3];
  if (!hex || !parseHex(*hex, target)) return "indigo";
  std::string best = "indigo";
  long bestDistance = -1;
  for (const auto& entry : kPalette) {
    int c[3];
    parseHex(entry.hex, c);
    long d = long(c[0] - target[0]) * (c[0] - target[0]) + long(c[1] - target[1]) * (c[1] - target[1]) +
             long(c[2] - target[2]) * (c[2] - target[2]);
    if (bestDistance < 0 || d < bestDistance) {
      bestDistance = d;
      best = entry.key;
    }
  }
  return best;
}

std::optional<std::string> googleEventColor(const std::optional<std::string>& colorId) {
  static const std::pair<const char*, const char*> kGoogle[] = {
      {"1", "#7986cb"}, {"2", "#33b679"}, {"3", "#8e24aa"}, {"4", "#e67c73"},  {"5", "#f6c026"}, {"6", "#f5511d"},
      {"7", "#039be5"}, {"8", "#616161"}, {"9", "#3f51b5"}, {"10", "#0b8043"}, {"11", "#d60000"}};
  if (!colorId || colorId->empty()) return std::nullopt;
  for (const auto& [id, hex] : kGoogle)
    if (*colorId == id) return nearestCalendarColor(std::string(hex));
  return std::nullopt;
}

std::vector<std::string> toRRuleLines(const std::optional<shiba::CalendarRecurrence>& recurrence) {
  if (!recurrence) return {};
  static const char* kFreq[] = {"DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
  static const char* kDays[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
  const auto& r = *recurrence;
  int interval = std::max(1, r.interval == 0 ? 1 : r.interval);
  std::set<int> days;
  for (int d : r.daysOfWeek)
    if (d >= 0 && d <= 6) days.insert(d);
  int count = std::max(0, r.count);
  std::string parts = std::string("FREQ=") + kFreq[static_cast<int>(r.freq)];
  if (interval > 1) parts += ";INTERVAL=" + std::to_string(interval);
  if (r.freq == shiba::CalendarRecurrenceFreq::Weekly && !days.empty()) {
    parts += ";BYDAY=";
    bool first = true;
    for (int d : days) {
      if (!first) parts += ",";
      parts += kDays[d];
      first = false;
    }
  }
  if (count > 0) {
    parts += ";COUNT=" + std::to_string(count);
  } else if (r.untilMs) {
    // toISOString() without '-', ':' and milliseconds: 20261208T120000Z
    std::string iso = core::toIsoString(*r.untilMs);
    std::string out;
    for (size_t i = 0; i < iso.size(); ++i) {
      char c = iso[i];
      if (c == '-' || c == ':') continue;
      if (c == '.') {
        i += 3;
        continue;
      }
      out.push_back(c);
    }
    parts += ";UNTIL=" + out;
  }
  return {"RRULE:" + parts};
}

std::optional<GoogleEventInstance> mapGoogleEvent(const nlohmann::json& raw, const std::vector<int>& calendarDefaults) {
  GoogleEventInstance e;
  e.cancelled = optStr(raw, "status").value_or("") == "cancelled";
  nlohmann::json start = raw.is_object() && raw.contains("start") ? raw["start"] : nlohmann::json();
  nlohmann::json end = raw.is_object() && raw.contains("end") ? raw["end"] : nlohmann::json();
  auto startDate = optStr(start, "date");
  auto endDate = optStr(end, "date");
  e.allDay = startDate.has_value() && !startDate->empty();

  // 'YYYY-MM-DD' -> local midnight: all-day events are calendar-day facts.
  auto parseAllDay = [](const std::string& d) {
    int y = 1970, m = 1, day = 1;
    std::sscanf(d.c_str(), "%d-%d-%d", &y, &m, &day);
    return core::fromLocal(y, m - 1, day);
  };
  if (e.allDay) {
    e.startMs = parseAllDay(*startDate);
    // Google's all-day end date is already exclusive, like endMs here.
    e.endMs = endDate ? parseAllDay(*endDate) : e.startMs + 24LL * 60 * 60 * 1000;
  } else {
    auto startIso = optStr(start, "dateTime");
    if (!startIso) return std::nullopt;
    e.startMs = core::parseIsoString(*startIso);
    auto endIso = optStr(end, "dateTime");
    e.endMs = endIso ? core::parseIsoString(*endIso) : e.startMs + 60LL * 60 * 1000;
    if (e.startMs == 0 || (endIso && e.endMs == 0)) return std::nullopt;  // Date.parse -> NaN
  }

  std::vector<int> reminders;
  const nlohmann::json rem = raw.is_object() && raw.contains("reminders") ? raw["reminders"] : nlohmann::json();
  if (rem.is_object() && rem.value("useDefault", false)) {
    reminders = calendarDefaults;
  } else if (rem.is_object() && rem.contains("overrides") && rem["overrides"].is_array()) {
    for (const auto& o : rem["overrides"])
      if (o.is_object() && o.contains("minutes") && o["minutes"].is_number()) reminders.push_back(o["minutes"].get<int>());
  }
  std::set<int> unique(reminders.begin(), reminders.end());
  e.reminderMinutes.assign(unique.begin(), unique.end());

  e.googleEventId = optStr(raw, "id").value_or("");
  e.recurringEventId = optStr(raw, "recurringEventId");
  std::string title = trim(optStr(raw, "summary").value_or(""));
  e.title = title.empty() ? "(No title)" : title;
  e.description = optStr(raw, "description").value_or("");
  e.location = optStr(raw, "location").value_or("");
  if (auto updated = optStr(raw, "updated"); updated && !updated->empty()) {
    int64_t t = core::parseIsoString(*updated);
    if (t != 0) e.googleUpdatedAt = t;
  }
  e.color = googleEventColor(optStr(raw, "colorId"));
  return e;
}

nlohmann::json toGoogleEventBody(const shiba::CalendarEvent& event, const std::string& timeZone) {
  nlohmann::json body = nlohmann::json::object();
  body["summary"] = event.title;
  if (!event.description.empty()) body["description"] = event.description;
  if (!event.location.empty()) body["location"] = event.location;
  auto timed = [&](int64_t ms) {
    nlohmann::json j = {{"dateTime", core::toIsoString(ms)}};
    if (!timeZone.empty()) j["timeZone"] = timeZone;
    return j;
  };
  body["start"] = event.allDay ? nlohmann::json{{"date", core::localDateKey(event.startMs)}} : timed(event.startMs);
  body["end"] = event.allDay ? nlohmann::json{{"date", core::localDateKey(event.endMs)}} : timed(event.endMs);
  if (event.recurrence) body["recurrence"] = toRRuleLines(event.recurrence);
  nlohmann::json overrides = nlohmann::json::array();
  for (int m : event.reminderMinutes) overrides.push_back({{"method", "popup"}, {"minutes", m}});
  body["reminders"] = {{"useDefault", false}, {"overrides", overrides}};
  return body;
}

// ---- Client ----

struct GoogleCalendarClient::Impl {
  std::shared_ptr<HttpClient> http;
  std::shared_ptr<SecretStore> secrets;
  GoogleCalendarStore store;
  GoogleCalendarOptions options;

  // Transient state, deliberately not persisted (status derives from storage).
  std::mutex mutex;
  std::optional<std::string> transientError;
  std::optional<int64_t> syncingSince;
  bool connecting = false;
  std::mutex tokenMutex;  // serialises token refreshes

  // Loopback wait state.
  std::mutex loopMutex;
  std::condition_variable loopCv;
  bool loopDone = false;
  std::optional<std::string> loopCode;
  std::string loopError;

  int64_t now() const { return options.now ? options.now() : core::nowMs(); }

  // ---- stored secrets ----
  std::optional<nlohmann::json> readJson(const char* key) {
    if (!secrets) return std::nullopt;
    auto raw = secrets->getItem(key);
    if (!raw) return std::nullopt;
    auto j = nlohmann::json::parse(*raw, nullptr, false);
    // Corrupt blob = "not connected" rather than a failure the user can't escape.
    if (!j.is_object()) return std::nullopt;
    return j;
  }

  std::optional<GoogleCredentials> storedCredentials() {
    auto j = readJson(kCredentialsKey);
    if (!j) return std::nullopt;
    auto id = optStr(*j, "clientId");
    if (!id || id->empty()) return std::nullopt;
    return GoogleCredentials{*id, optStr(*j, "clientSecret")};
  }

  std::optional<GoogleCredentials> resolveCredentials() {
    if (auto c = storedCredentials()) return c;
    if (options.buildCredentials && !options.buildCredentials->clientId.empty()) return options.buildCredentials;
    return std::nullopt;
  }

  std::optional<GoogleTokens> storedTokens() {
    auto j = readJson(kTokenKey);
    if (!j) return std::nullopt;
    auto rt = optStr(*j, "refreshToken");
    if (!rt) return std::nullopt;
    GoogleTokens t;
    t.refreshToken = *rt;
    t.accessToken = optStr(*j, "accessToken");
    t.expiresAt = j->contains("expiresAt") && (*j)["expiresAt"].is_number() ? (*j)["expiresAt"].get<int64_t>() : 0;
    t.account = optStr(*j, "account");
    return t;
  }

  void saveTokens(const GoogleTokens& t) {
    nlohmann::json j = {{"refreshToken", t.refreshToken},
                        {"accessToken", t.accessToken ? nlohmann::json(*t.accessToken) : nlohmann::json(nullptr)},
                        {"expiresAt", t.expiresAt},
                        {"account", t.account ? nlohmann::json(*t.account) : nlohmann::json(nullptr)}};
    if (secrets) secrets->setItem(kTokenKey, j.dump());
  }

  void clearTokens() {
    if (secrets) secrets->removeItem(kTokenKey);
  }

  shiba::GoogleCalendarState state() {
    auto credentials = resolveCredentials();
    auto tokens = storedTokens();
    GoogleStoredState stored = store.getStoredGoogleState ? store.getStoredGoogleState() : GoogleStoredState{};
    shiba::GoogleCalendarState s;
    std::lock_guard<std::mutex> lock(mutex);
    s.status = connecting       ? shiba::GoogleCalendarStatus::Connecting
               : transientError ? shiba::GoogleCalendarStatus::Error
               : tokens         ? shiba::GoogleCalendarStatus::Connected
                                : shiba::GoogleCalendarStatus::Disconnected;
    s.account = tokens && tokens->account ? tokens->account : stored.account;
    s.lastSyncedAt = stored.lastSyncedAt;
    s.syncingSince = syncingSince;
    s.message = transientError;
    s.configured = credentials.has_value();
    s.customCredentials = storedCredentials().has_value();
    return s;
  }

  void setTransientError(std::optional<std::string> e) {
    std::lock_guard<std::mutex> lock(mutex);
    transientError = std::move(e);
  }

  // ---- token endpoint ----
  nlohmann::json postToken(const std::vector<std::pair<std::string, std::string>>& form) {
    HttpRequest req(HttpMethod::Post, options.endpoints.token);
    req.header("Content-Type", "application/x-www-form-urlencoded");
    req.body = formEncode(form);
    HttpResponse res = http->send(req);
    if (res.networkError()) throw GoogleError("fetch failed");
    auto j = res.json();
    if (!j) throw GoogleError("Token request failed (" + std::to_string(res.status) + ")", res.status);
    auto error = optStr(*j, "error");
    if (!res.ok() || error) {
      auto desc = optStr(*j, "error_description");
      std::string msg = desc && !desc->empty() ? *desc
                        : error && !error->empty() ? *error
                                                   : "Token request failed (" + std::to_string(res.status) + ")";
      throw GoogleError(msg, res.status);
    }
    return *j;
  }

  std::optional<std::string> fetchAccountEmail(const std::string& token) {
    // Purely cosmetic: a missing email must never fail the connection.
    HttpRequest req(HttpMethod::Get, options.endpoints.userinfo);
    req.header("Authorization", "Bearer " + token);
    HttpResponse res = http->send(req);
    if (!res.ok()) return std::nullopt;
    auto j = res.json();
    return j ? optStr(*j, "email") : std::nullopt;
  }

  std::string accessToken(bool force) {
    std::lock_guard<std::mutex> lock(tokenMutex);
    auto tokens = storedTokens();
    if (!tokens) throw GoogleError("Google Calendar is not connected.");
    // 60 s of slack so a token can't expire between this check and the request.
    if (!force && tokens->accessToken && tokens->expiresAt - now() > 60'000) return *tokens->accessToken;
    auto credentials = resolveCredentials();
    if (!credentials) throw GoogleError("No Google OAuth client is configured.");
    std::vector<std::pair<std::string, std::string>> form{{"client_id", credentials->clientId}};
    if (credentials->clientSecret && !credentials->clientSecret->empty())
      form.emplace_back("client_secret", *credentials->clientSecret);
    form.emplace_back("refresh_token", tokens->refreshToken);
    form.emplace_back("grant_type", "refresh_token");
    nlohmann::json refreshed = postToken(form);
    auto access = optStr(refreshed, "access_token");
    if (!access || access->empty()) throw GoogleError("Google did not return an access token.");
    int64_t expiresIn = refreshed.contains("expires_in") && refreshed["expires_in"].is_number()
                            ? refreshed["expires_in"].get<int64_t>()
                            : 3600;
    tokens->accessToken = *access;
    tokens->expiresAt = now() + expiresIn * 1000;
    saveTokens(*tokens);
    return *access;
  }

  // api<T>(): JSON in/out, one forced refresh on 401.
  nlohmann::json api(const std::string& path, HttpMethod method = HttpMethod::Get, const std::string& body = "",
                     bool retryOn401 = true) {
    std::string token = accessToken(false);
    HttpRequest req(method, options.endpoints.apiBase + path);
    req.header("Authorization", "Bearer " + token);
    req.header("Content-Type", "application/json");
    req.body = body;
    HttpResponse res = http->send(req);
    if (res.networkError()) throw GoogleError("fetch failed");
    // A 401 with a token we believed valid: one forced refresh tells "expired"
    // apart from "actually revoked".
    if (res.status == 401 && retryOn401) {
      accessToken(true);
      return api(path, method, body, false);
    }
    if (!res.ok()) {
      std::string detail = std::to_string(res.status) + " " + res.statusText;
      if (auto j = res.json(); j && j->is_object() && j->contains("error") && (*j)["error"].is_object()) {
        auto m = optStr((*j)["error"], "message");
        if (m && !m->empty()) detail = *m;
      }
      throw GoogleError(detail, res.status);
    }
    if (res.status == 204) return nullptr;
    auto j = res.json();
    if (!j) throw GoogleError("Unexpected response from Google", res.status);
    return *j;
  }

  std::string pushEvent(const shiba::CalendarEvent& event, const std::string& googleCalendarId) {
    const std::string body = toGoogleEventBody(event, options.timeZone ? options.timeZone() : std::string()).dump();
    const std::string path = "/calendars/" + encodeURIComponent(googleCalendarId) + "/events";
    auto updatedAt = [](const nlohmann::json& j) -> std::optional<int64_t> {
      auto u = optStr(j, "updated");
      if (!u) return std::nullopt;
      int64_t t = core::parseIsoString(*u);
      return t ? std::optional<int64_t>(t) : std::nullopt;
    };
    if (event.googleEventId && !event.googleEventId->empty()) {
      try {
        nlohmann::json updated = api(path + "/" + encodeURIComponent(*event.googleEventId), HttpMethod::Patch, body);
        std::string id = optStr(updated, "id").value_or("");
        if (store.markEventSynced) store.markEventSynced(event.id, id, updatedAt(updated));
        return id;
      } catch (const GoogleError& e) {
        // Gone upstream (deleted in Google while we held an edit): re-create it
        // rather than dropping the user's event.
        if (e.status != 404 && e.status != 410) throw;
      }
    }
    nlohmann::json created = api(path, HttpMethod::Post, body);
    std::string id = optStr(created, "id").value_or("");
    if (store.markEventSynced) store.markEventSynced(event.id, id, updatedAt(created));
    return id;
  }

  void pushPendingEvents() {
    if (!store.listPendingSyncEvents || !store.listCalendars) return;
    auto calendars = store.listCalendars();
    for (const auto& event : store.listPendingSyncEvents()) {
      auto cal = std::find_if(calendars.begin(), calendars.end(), [&](const auto& c) { return c.id == event.calendarId; });
      if (cal == calendars.end() || !cal->googleId || cal->readOnly) continue;
      try {
        pushEvent(event, *cal->googleId);
      } catch (const std::exception&) {
        // Left pending for the next sync; one bad event must not stop the rest.
      }
    }
  }

  std::vector<nlohmann::json> fetchCalendarList() {
    std::vector<nlohmann::json> entries;
    std::optional<std::string> pageToken;
    do {
      std::vector<std::pair<std::string, std::string>> q{{"maxResults", "250"}, {"showDeleted", "false"}};
      if (pageToken) q.emplace_back("pageToken", *pageToken);
      nlohmann::json page = api("/users/me/calendarList?" + formEncode(q));
      if (page.contains("items") && page["items"].is_array())
        for (const auto& item : page["items"]) entries.push_back(item);
      pageToken = optStr(page, "nextPageToken");
      if (pageToken && pageToken->empty()) pageToken.reset();
    } while (pageToken);
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [](const nlohmann::json& e) { return e.is_object() && e.value("deleted", false); }),
                  entries.end());
    return entries;
  }

  std::vector<GoogleEventInstance> fetchEvents(const std::string& googleCalendarId, int64_t windowStartMs,
                                               int64_t windowEndMs, const std::vector<int>& defaults) {
    std::vector<GoogleEventInstance> instances;
    std::optional<std::string> pageToken;
    do {
      // singleEvents=true: Google expands recurring events server-side, which is
      // why this app needs no RRULE parser.
      std::vector<std::pair<std::string, std::string>> q{{"singleEvents", "true"},
                                                         {"orderBy", "startTime"},
                                                         {"maxResults", "2500"},
                                                         {"timeMin", core::toIsoString(windowStartMs)},
                                                         {"timeMax", core::toIsoString(windowEndMs)}};
      if (pageToken) q.emplace_back("pageToken", *pageToken);
      nlohmann::json page = api("/calendars/" + encodeURIComponent(googleCalendarId) + "/events?" + formEncode(q));
      if (page.contains("items") && page["items"].is_array())
        for (const auto& raw : page["items"])
          if (auto mapped = mapGoogleEvent(raw, defaults)) instances.push_back(std::move(*mapped));
      pageToken = optStr(page, "nextPageToken");
      if (pageToken && pageToken->empty()) pageToken.reset();
    } while (pageToken);
    return instances;
  }
};

GoogleCalendarClient::GoogleCalendarClient(std::shared_ptr<HttpClient> http, std::shared_ptr<SecretStore> secrets,
                                           GoogleCalendarStore store, GoogleCalendarOptions options)
    : impl_(std::make_unique<Impl>()) {
  impl_->http = http ? std::move(http) : std::make_shared<HttpClient>();
  impl_->secrets = std::move(secrets);
  impl_->store = std::move(store);
  impl_->options = std::move(options);
}

GoogleCalendarClient::~GoogleCalendarClient() { cancelConnect(); }

shiba::GoogleCalendarState GoogleCalendarClient::getState() { return impl_->state(); }

bool GoogleCalendarClient::isConnected() { return impl_->storedTokens().has_value(); }

std::optional<std::string> GoogleCalendarClient::setCredentials(const std::string& clientId, const std::string& clientSecret) {
  std::string id = trim(clientId);
  if (id.empty()) return std::string("A client ID is required.");
  std::string secret = trim(clientSecret);
  nlohmann::json j = {{"clientId", id}, {"clientSecret", secret.empty() ? nlohmann::json(nullptr) : nlohmann::json(secret)}};
  if (!impl_->secrets) return std::string("No secure storage is available, so the Google connection cannot be stored securely.");
  impl_->secrets->setItem(kCredentialsKey, j.dump());
  impl_->setTransientError(std::nullopt);
  return std::nullopt;
}

void GoogleCalendarClient::clearCredentials() {
  if (impl_->secrets) impl_->secrets->removeItem(kCredentialsKey);
}

std::optional<std::string> GoogleCalendarClient::accessToken(bool force, std::string* error) {
  try {
    return impl_->accessToken(force);
  } catch (const std::exception& e) {
    if (error) *error = e.what();
    return std::nullopt;
  }
}

void GoogleCalendarClient::cancelConnect() {
  std::lock_guard<std::mutex> lock(impl_->loopMutex);
  if (!impl_->loopDone) {
    impl_->loopDone = true;
    impl_->loopError = "Google sign-in was cancelled.";
  }
  impl_->loopCv.notify_all();
}

shiba::GoogleCalendarState GoogleCalendarClient::connect() {
  Impl& d = *impl_;
  auto credentials = d.resolveCredentials();
  {
    std::lock_guard<std::mutex> lock(d.mutex);
    // "A Google sign-in is already in progress.": the running attempt owns the
    // state, so report it (status Connecting) instead of starting another.
    if (d.connecting) credentials.reset();
    else if (credentials) {
      d.connecting = true;
      d.transientError.reset();
    }
  }
  if (!credentials) {
    if (d.state().status != shiba::GoogleCalendarStatus::Connecting)
      d.setTransientError(std::string("No Google OAuth client is configured. Add a client ID in Settings to connect."));
    return d.state();
  }
  {
    std::lock_guard<std::mutex> lock(d.loopMutex);
    d.loopDone = false;
    d.loopCode.reset();
    d.loopError.clear();
  }

  // Declared before the server so it outlives every request the server handles.
  auto settle = [&d](std::optional<std::string> code, std::string error) {
    std::lock_guard<std::mutex> lock(d.loopMutex);
    if (d.loopDone) return;
    d.loopDone = true;
    d.loopCode = std::move(code);
    d.loopError = std::move(error);
    d.loopCv.notify_all();
  };
  httplib::Server server;
  std::thread serverThread;
  auto closeServer = [&] {
    server.stop();
    if (serverThread.joinable()) serverThread.join();
  };

  try {
    const std::string state = base64UrlEncode(randomBytes(24));
    const std::string codeVerifier = base64UrlEncode(randomBytes(48));
    const std::string codeChallenge = base64UrlEncode(sha256Bytes(codeVerifier));

    // The port is part of redirect_uri, so the server starts before the URL is built.
    server.Get(".*", [&, state](const httplib::Request& req, httplib::Response& res) {
      res.set_header("Connection", "close");
      if (req.path != "/oauth2callback") {
        res.status = 404;
        return;
      }
      std::string error = req.get_param_value("error");
      std::string returnedCode = req.get_param_value("code");
      std::string returnedState = req.get_param_value("state");
      // Bind the response to *our* request: any page the user visits could hit
      // this port and hand us a code from another client.
      if (!req.has_param("state") || returnedState != state) {
        res.status = 400;
        res.set_content(resultPage("Something went wrong", "The sign-in response did not match this request."), "text/html");
        settle(std::nullopt, "OAuth state mismatch — the sign-in response was discarded.");
        return;
      }
      if (!error.empty() || returnedCode.empty()) {
        // access_denied covers both Cancel and a client still in Testing mode.
        res.status = 400;
        res.set_content(resultPage("Sign-in not completed",
                                   "You can close this tab and return to Shiba Track, where the reason is explained."),
                        "text/html");
        settle(std::nullopt, error == "access_denied" ? std::string(kGoogleAccessDeniedMessage)
                                                       : (error.empty() ? std::string("No code returned.") : error));
        return;
      }
      res.status = 200;
      res.set_content(resultPage("Google Calendar connected", "You can close this tab and return to Shiba Track."),
                      "text/html");
      settle(returnedCode, "");
    });
    // Port 0: any free port; Google accepts any loopback port for desktop clients.
    server.set_socket_options(detail::exclusiveListenSocketOptions);
    int port = server.bind_to_any_port("127.0.0.1");
    if (port <= 0) throw GoogleError("Could not open a local port for the Google sign-in.");
    serverThread = std::thread([&server] { server.listen_after_bind(); });
    server.wait_until_ready();
    const std::string redirectUri = "http://127.0.0.1:" + std::to_string(port) + "/oauth2callback";

    // access_type=offline + prompt=consent: without both, reconnecting an
    // already-approved account yields no refresh token.
    std::string authUrl = d.options.endpoints.auth + "?" +
                          formEncode({{"client_id", credentials->clientId},
                                      {"redirect_uri", redirectUri},
                                      {"response_type", "code"},
                                      {"scope", kGoogleScopes},
                                      {"state", state},
                                      {"code_challenge", codeChallenge},
                                      {"code_challenge_method", "S256"},
                                      {"access_type", "offline"},
                                      {"prompt", "consent"}});
    if (d.options.openUrl) d.options.openUrl(authUrl);

    std::string code;
    {
      std::unique_lock<std::mutex> lock(d.loopMutex);
      bool done = d.loopCv.wait_for(lock, std::chrono::milliseconds(d.options.authTimeoutMs), [&d] { return d.loopDone; });
      if (!done) {
        d.loopDone = true;
        throw GoogleError("Timed out waiting for Google sign-in.");
      }
      if (!d.loopCode) throw GoogleError(d.loopError);
      code = *d.loopCode;
    }
    closeServer();

    std::vector<std::pair<std::string, std::string>> form{{"code", code}, {"client_id", credentials->clientId}};
    if (credentials->clientSecret && !credentials->clientSecret->empty())
      form.emplace_back("client_secret", *credentials->clientSecret);
    form.emplace_back("redirect_uri", redirectUri);
    form.emplace_back("grant_type", "authorization_code");
    form.emplace_back("code_verifier", codeVerifier);
    nlohmann::json tokens = d.postToken(form);

    auto refreshToken = optStr(tokens, "refresh_token");
    if (!refreshToken || refreshToken->empty())
      throw GoogleError(
          "Google did not return a refresh token. Remove the app from your Google account permissions and try again.");
    auto access = optStr(tokens, "access_token");
    std::optional<std::string> account = access ? d.fetchAccountEmail(*access) : std::nullopt;
    int64_t expiresIn =
        tokens.contains("expires_in") && tokens["expires_in"].is_number() ? tokens["expires_in"].get<int64_t>() : 3600;
    d.saveTokens(GoogleTokens{*refreshToken, access, d.now() + expiresIn * 1000, account});
    if (d.store.setStoredGoogleState) {
      GoogleStatePatch patch;
      patch.setAccount = true;
      patch.account = account;
      d.store.setStoredGoogleState(patch);
    }
  } catch (const std::exception& e) {
    d.setTransientError(std::string(e.what()));
  }
  closeServer();
  {
    std::lock_guard<std::mutex> lock(d.mutex);
    d.connecting = false;
  }
  return d.state();
}

shiba::GoogleCalendarState GoogleCalendarClient::disconnect() {
  Impl& d = *impl_;
  if (auto tokens = d.storedTokens()) {
    // Best effort: local tokens are cleared either way.
    HttpRequest req(HttpMethod::Post, d.options.endpoints.revoke);
    req.header("Content-Type", "application/x-www-form-urlencoded");
    req.body = formEncode({{"token", tokens->refreshToken}});
    d.http->send(req);
  }
  d.clearTokens();
  if (d.store.clearGoogleCalendarData) d.store.clearGoogleCalendarData();
  d.setTransientError(std::nullopt);
  return d.state();
}

shiba::GoogleCalendarState GoogleCalendarClient::sync(int64_t windowStartMs, int64_t windowEndMs) {
  Impl& d = *impl_;
  if (!isConnected()) return d.state();
  bool alreadySyncing = false;
  {
    std::lock_guard<std::mutex> lock(d.mutex);
    if (d.syncingSince) alreadySyncing = true;
    else d.syncingSince = d.now();
  }
  if (alreadySyncing) return d.state();
  try {
    d.pushPendingEvents();
    std::vector<nlohmann::json> remote = d.fetchCalendarList();
    std::map<std::string, std::vector<int>> defaultsByGoogleId;
    std::vector<GoogleCalendarInput> inputs;
    for (const auto& entry : remote) {
      std::string id = optStr(entry, "id").value_or("");
      std::vector<int> defaults;
      if (entry.contains("defaultReminders") && entry["defaultReminders"].is_array())
        for (const auto& r : entry["defaultReminders"])
          if (r.is_object() && r.contains("minutes") && r["minutes"].is_number()) defaults.push_back(r["minutes"].get<int>());
      defaultsByGoogleId[id] = defaults;
      GoogleCalendarInput in;
      in.googleId = id;
      std::string override_ = trim(optStr(entry, "summaryOverride").value_or(""));
      std::string summary = trim(optStr(entry, "summary").value_or(""));
      in.name = !override_.empty() ? override_ : !summary.empty() ? summary : id;
      in.color = nearestCalendarColor(optStr(entry, "backgroundColor"));
      // 'reader' / 'freeBusyReader' can't be written to.
      std::string role = optStr(entry, "accessRole").value_or("");
      in.readOnly = role != "owner" && role != "writer";
      in.primary = entry.is_object() && entry.contains("primary") && entry["primary"].is_boolean() && entry["primary"].get<bool>();
      inputs.push_back(std::move(in));
    }
    std::vector<shiba::CalendarCollection> calendars =
        d.store.replaceGoogleCalendars ? d.store.replaceGoogleCalendars(inputs) : std::vector<shiba::CalendarCollection>{};
    for (const auto& cal : calendars) {
      if (cal.source != shiba::CalendarSource::Google || !cal.googleId || !cal.visible) continue;
      auto it = defaultsByGoogleId.find(*cal.googleId);
      auto instances = d.fetchEvents(*cal.googleId, windowStartMs, windowEndMs,
                                     it == defaultsByGoogleId.end() ? std::vector<int>{} : it->second);
      if (d.store.applyGoogleSync) d.store.applyGoogleSync(cal.id, instances, windowStartMs, windowEndMs);
    }
    if (d.store.setStoredGoogleState) {
      GoogleStatePatch patch;
      patch.setLastSyncedAt = true;
      patch.lastSyncedAt = d.now();
      d.store.setStoredGoogleState(patch);
    }
    d.setTransientError(std::nullopt);
  } catch (const std::exception& e) {
    d.setTransientError(std::string(e.what()));
  }
  {
    std::lock_guard<std::mutex> lock(d.mutex);
    d.syncingSince.reset();
  }
  return d.state();
}

GoogleWriteResult GoogleCalendarClient::pushEvent(const shiba::CalendarEvent& event, const std::string& googleCalendarId) {
  GoogleWriteResult out;
  try {
    out.googleEventId = impl_->pushEvent(event, googleCalendarId);
  } catch (const GoogleError& e) {
    out.error = e.what();
    out.status = e.status;
  } catch (const std::exception& e) {
    out.error = e.what();
  }
  return out;
}

std::optional<std::string> GoogleCalendarClient::deleteRemoteEvent(const std::string& googleCalendarId,
                                                                   const std::string& googleEventId) {
  try {
    impl_->api("/calendars/" + encodeURIComponent(googleCalendarId) + "/events/" + encodeURIComponent(googleEventId),
               HttpMethod::Delete);
  } catch (const GoogleError& e) {
    // Already gone is success as far as the caller is concerned.
    if (e.status == 404 || e.status == 410) return std::nullopt;
    return std::string(e.what());
  } catch (const std::exception& e) {
    return std::string(e.what());
  }
  return std::nullopt;
}

}  // namespace shiba::net
