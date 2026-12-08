// Google Calendar over OAuth 2.0 for installed apps: a port of
// src/main/googleCalendar.ts. PKCE plus a loopback redirect on a random
// 127.0.0.1 port (the flow Google mandates for desktop clients; the custom
// shibatrack:// scheme is not accepted for them).
//
// Same scopes, endpoints, prompts and error texts as the TS. Tokens and
// user-supplied client credentials go through an injected SecretStore under
// "google-calendar-token" / "google-oauth-client" with the TS JSON shapes. The
// Electron app keeps both per identity (<identity>/data/*.bin), so the app should
// hand this client a store scoped to the active identity.
//
// The TS reads/writes the calendar store directly; here those calls are the
// injected GoogleCalendarStore callbacks (core-data's calendar store).
// Every method blocks; call from a worker thread. Nothing throws.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"
#include "shiba/net/http.hpp"
#include "shiba/net/interfaces.hpp"

namespace shiba::net {

inline constexpr const char* kGoogleScopes =
    "https://www.googleapis.com/auth/calendar https://www.googleapis.com/auth/userinfo.email";

// Shown verbatim when Google refuses the sign-in (access_denied).
extern const char* const kGoogleAccessDeniedMessage;

struct GoogleCredentials {
  std::string clientId;
  // Issued for "Desktop app" clients and expected by the token endpoint, but not
  // confidential for installed apps: PKCE protects the exchange.
  std::optional<std::string> clientSecret;
};

struct GoogleTokens {
  std::string refreshToken;
  std::optional<std::string> accessToken;
  int64_t expiresAt = 0;  // epoch ms
  std::optional<std::string> account;
};

// store/calendar.ts GoogleEventInstance
struct GoogleEventInstance {
  std::string googleEventId;
  std::optional<std::string> recurringEventId;
  std::string title;
  std::string description;
  std::string location;
  bool allDay = false;
  int64_t startMs = 0;
  int64_t endMs = 0;  // exclusive
  std::vector<int> reminderMinutes;
  std::optional<int64_t> googleUpdatedAt;
  std::optional<std::string> color;  // palette key from colorId
  bool cancelled = false;
};

// One entry passed to replaceGoogleCalendars().
struct GoogleCalendarInput {
  std::string googleId;
  std::string name;
  std::string color;  // palette key
  bool readOnly = false;
  bool primary = false;
};

struct GoogleStoredState {
  std::optional<std::string> account;
  std::optional<int64_t> lastSyncedAt;
};

// Partial<GoogleStateSnapshot> for setStoredGoogleState().
struct GoogleStatePatch {
  bool setAccount = false;
  std::optional<std::string> account;
  bool setLastSyncedAt = false;
  std::optional<int64_t> lastSyncedAt;
};

struct GoogleCalendarStore {
  std::function<std::vector<shiba::CalendarCollection>()> listCalendars;
  std::function<std::vector<shiba::CalendarEvent>()> listPendingSyncEvents;
  std::function<void(const std::string& eventId, const std::string& googleEventId, std::optional<int64_t> googleUpdatedAt)>
      markEventSynced;
  // Returns every calendar after the replace (local ones included).
  std::function<std::vector<shiba::CalendarCollection>(const std::vector<GoogleCalendarInput>&)> replaceGoogleCalendars;
  std::function<void(const std::string& calendarId, const std::vector<GoogleEventInstance>&, int64_t windowStartMs,
                     int64_t windowEndMs)>
      applyGoogleSync;
  std::function<GoogleStoredState()> getStoredGoogleState;
  std::function<void(const GoogleStatePatch&)> setStoredGoogleState;
  std::function<void()> clearGoogleCalendarData;
};

struct GoogleEndpoints {
  std::string auth = "https://accounts.google.com/o/oauth2/v2/auth";
  std::string token = "https://oauth2.googleapis.com/token";
  std::string revoke = "https://oauth2.googleapis.com/revoke";
  std::string userinfo = "https://www.googleapis.com/oauth2/v3/userinfo";
  std::string apiBase = "https://www.googleapis.com/calendar/v3";
};

struct GoogleCalendarOptions {
  Clock now;        // default core::nowMs
  OpenUrl openUrl;  // shell.openExternal
  // IANA zone name (Intl...resolvedOptions().timeZone) from platform/. When it
  // returns "" the `timeZone` field is left out of timed events.
  std::function<std::string()> timeZone;
  // MAIN_VITE_GOOGLE_CLIENT_ID / _SECRET baked in at build time (optional).
  std::optional<GoogleCredentials> buildCredentials;
  int64_t authTimeoutMs = 5 * 60 * 1000;  // AUTH_TIMEOUT_MS
  GoogleEndpoints endpoints;
};

struct GoogleWriteResult {
  std::optional<std::string> googleEventId;
  std::optional<std::string> error;
  int status = 0;
};

class GoogleCalendarClient {
 public:
  GoogleCalendarClient(std::shared_ptr<HttpClient> http, std::shared_ptr<SecretStore> secrets, GoogleCalendarStore store,
                       GoogleCalendarOptions options = {});
  ~GoogleCalendarClient();

  shiba::GoogleCalendarState getState();
  bool isConnected();

  // User-supplied credentials win over the build's.
  std::optional<std::string> setCredentials(const std::string& clientId, const std::string& clientSecret);
  void clearCredentials();

  // Runs the whole browser sign-in. Blocks until the redirect arrives, it fails,
  // it times out (5 min), or cancelConnect() is called.
  shiba::GoogleCalendarState connect();
  void cancelConnect();
  shiba::GoogleCalendarState disconnect();

  // Flushes pending local edits, then pulls the calendar list and the events of
  // every visible Google calendar in the window.
  shiba::GoogleCalendarState sync(int64_t windowStartMs, int64_t windowEndMs);

  GoogleWriteResult pushEvent(const shiba::CalendarEvent& event, const std::string& googleCalendarId);
  std::optional<std::string> deleteRemoteEvent(const std::string& googleCalendarId, const std::string& googleEventId);

  // A usable access token, refreshed when expired or within 60 s of expiry.
  std::optional<std::string> accessToken(bool force, std::string* error = nullptr);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// ---- Pure helpers (shared/calendarColors.ts, calendarRecurrence.ts, mapping) ----

std::string nearestCalendarColor(const std::optional<std::string>& hex);
std::optional<std::string> googleEventColor(const std::optional<std::string>& colorId);
std::vector<std::string> toRRuleLines(const std::optional<shiba::CalendarRecurrence>& recurrence);
// mapInstance(): nullopt when the event has no usable start.
std::optional<GoogleEventInstance> mapGoogleEvent(const nlohmann::json& raw, const std::vector<int>& calendarDefaults);
// toGoogleBody(): `timeZone` is omitted when empty.
nlohmann::json toGoogleEventBody(const shiba::CalendarEvent& event, const std::string& timeZone);

}  // namespace shiba::net
