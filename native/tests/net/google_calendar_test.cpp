#include <doctest/doctest.h>

#include <thread>

#include "mock_server.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/encoding.hpp"
#include "shiba/net/google_calendar.hpp"

using namespace shiba::net;
using namespace shiba::test;

namespace {

struct GoogleFixture {
  MockServer server;
  FakeClock clock;
  std::shared_ptr<MemoryKeyValueStore> secrets = std::make_shared<MemoryKeyValueStore>();
  std::vector<shiba::CalendarCollection> calendars;
  std::vector<shiba::CalendarEvent> pending;
  std::vector<std::tuple<std::string, std::string>> synced;  // (eventId, googleEventId)
  std::map<std::string, std::vector<GoogleEventInstance>> applied;
  std::vector<GoogleCalendarInput> replacedWith;
  GoogleStoredState stored;
  bool cleared = false;
  OpenUrl openUrl;

  GoogleCalendarStore store() {
    GoogleCalendarStore s;
    s.listCalendars = [this] { return calendars; };
    s.listPendingSyncEvents = [this] { return pending; };
    s.markEventSynced = [this](const std::string& id, const std::string& gid, std::optional<int64_t>) {
      synced.emplace_back(id, gid);
    };
    s.replaceGoogleCalendars = [this](const std::vector<GoogleCalendarInput>& in) {
      replacedWith = in;
      std::vector<shiba::CalendarCollection> out;
      for (const auto& c : in) {
        shiba::CalendarCollection col;
        col.id = "local-" + c.googleId;
        col.googleId = c.googleId;
        col.name = c.name;
        col.source = shiba::CalendarSource::Google;
        col.visible = c.googleId != "hidden@group";
        col.readOnly = c.readOnly;
        out.push_back(col);
      }
      calendars = out;
      return out;
    };
    s.applyGoogleSync = [this](const std::string& id, const std::vector<GoogleEventInstance>& ev, int64_t, int64_t) {
      applied[id] = ev;
    };
    s.getStoredGoogleState = [this] { return stored; };
    s.setStoredGoogleState = [this](const GoogleStatePatch& p) {
      if (p.setAccount) stored.account = p.account;
      if (p.setLastSyncedAt) stored.lastSyncedAt = p.lastSyncedAt;
    };
    s.clearGoogleCalendarData = [this] { cleared = true; };
    return s;
  }

  std::unique_ptr<GoogleCalendarClient> make(int64_t authTimeoutMs = 5000) {
    GoogleCalendarOptions o;
    o.now = [this] { return clock(); };
    o.endpoints.auth = server.url() + "/o/oauth2/v2/auth";
    o.endpoints.token = server.url() + "/token";
    o.endpoints.revoke = server.url() + "/revoke";
    o.endpoints.userinfo = server.url() + "/oauth2/v3/userinfo";
    o.endpoints.apiBase = server.url() + "/calendar/v3";
    o.buildCredentials = GoogleCredentials{"client-123.apps.googleusercontent.com", std::string("secret-xyz")};
    o.openUrl = [this](const std::string& url) { return openUrl ? openUrl(url) : true; };
    o.timeZone = [] { return std::string("Asia/Tokyo"); };
    o.authTimeoutMs = authTimeoutMs;
    return std::make_unique<GoogleCalendarClient>(std::make_shared<HttpClient>(), secrets, store(), o);
  }

  void connected(const std::string& access, int64_t expiresAt) {
    secrets->setItem("google-calendar-token", nlohmann::json{{"refreshToken", "refresh-1"},
                                                             {"accessToken", access},
                                                             {"expiresAt", expiresAt},
                                                             {"account", "me@gmail.com"}}
                                                  .dump());
  }
};

}  // namespace

TEST_CASE("google: an expired access token is refreshed before the request") {
  GoogleFixture f;
  f.connected("stale", f.clock() + 30'000);  // inside the 60 s slack
  f.server.reply("POST", "/token", 200, R"({"access_token":"fresh","expires_in":3599,"token_type":"Bearer"})");
  auto client = f.make();
  std::string err;
  auto token = client->accessToken(false, &err);
  REQUIRE(token);
  CHECK(*token == "fresh");
  auto req = f.server.requests("/token").at(0);
  CHECK(req.header("Content-Type") == "application/x-www-form-urlencoded");
  CHECK(req.body ==
        "client_id=client-123.apps.googleusercontent.com&client_secret=secret-xyz&refresh_token=refresh-1&grant_type="
        "refresh_token");
  auto stored = nlohmann::json::parse(*f.secrets->getItem("google-calendar-token"));
  CHECK(stored["accessToken"] == "fresh");
  CHECK(stored["expiresAt"] == f.clock() + 3599 * 1000);
  CHECK(stored["refreshToken"] == "refresh-1");

  // Still valid: no new refresh.
  CHECK(*client->accessToken(false) == "fresh");
  CHECK(f.server.count("/token") == 1);

  // Revoked refresh token: the error text comes from error_description.
  f.server.reply("POST", "/token", 400, R"({"error":"invalid_grant","error_description":"Token has been expired or revoked."})");
  CHECK_FALSE(client->accessToken(true, &err));
  CHECK(err == "Token has been expired or revoked.");
}

TEST_CASE("google: sync pages through the calendar list and events, visible calendars only") {
  GoogleFixture f;
  f.connected("tok", f.clock() + 3600'000);
  f.server.on("GET", "/calendar/v3/users/me/calendarList", [](const httplib::Request& req, httplib::Response& res) {
    if (!req.has_param("pageToken")) {
      res.set_content(R"({"items":[{"id":"me@gmail.com","summary":"Me","backgroundColor":"#e67c73","accessRole":"owner",
        "primary":true,"defaultReminders":[{"method":"popup","minutes":10}]}],"nextPageToken":"cal-p2"})",
                      "application/json");
    } else {
      res.set_content(R"({"items":[{"id":"hidden@group","summary":"Holidays","accessRole":"reader"},
        {"id":"gone@group","deleted":true}]})",
                      "application/json");
    }
  });
  f.server.on("GET", "/calendar/v3/calendars/me@gmail.com/events", [](const httplib::Request& req, httplib::Response& res) {
    if (!req.has_param("pageToken")) {
      res.set_content(R"({"items":[
        {"id":"e1","summary":"  Standup ","start":{"dateTime":"2026-05-28T09:00:00+09:00"},"end":{"dateTime":"2026-05-28T09:15:00+09:00"},
         "reminders":{"useDefault":true},"colorId":"11","updated":"2026-05-01T00:00:00.000Z"},
        {"id":"e2","status":"cancelled","start":{"dateTime":"2026-05-28T10:00:00Z"}},
        {"id":"e-nostart","status":"cancelled"}],"nextPageToken":"p2"})",
                      "application/json");
    } else {
      res.set_content(R"({"items":[{"id":"e3","start":{"date":"2026-05-29"},"end":{"date":"2026-05-30"},
        "reminders":{"overrides":[{"method":"popup","minutes":30},{"method":"email","minutes":30},{"method":"popup","minutes":5}]}}]})",
                      "application/json");
    }
  });
  auto client = f.make();
  const int64_t windowStart = shiba::core::parseIsoString("2026-05-01T00:00:00.000Z");
  const int64_t windowEnd = shiba::core::parseIsoString("2026-07-01T00:00:00.000Z");
  shiba::GoogleCalendarState st = client->sync(windowStart, windowEnd);
  CHECK(st.status == shiba::GoogleCalendarStatus::Connected);
  CHECK_FALSE(st.message);
  CHECK(st.lastSyncedAt.value_or(0) == f.clock());

  auto lists = f.server.requests("/calendar/v3/users/me/calendarList");
  REQUIRE(lists.size() == 2);
  CHECK(lists[0].param("maxResults") == "250");
  CHECK(lists[0].param("showDeleted") == "false");
  CHECK(lists[1].param("pageToken") == "cal-p2");
  REQUIRE(f.replacedWith.size() == 2);  // the deleted one is dropped
  CHECK(f.replacedWith[0].name == "Me");
  CHECK(f.replacedWith[0].color == "red");
  CHECK_FALSE(f.replacedWith[0].readOnly);
  CHECK(f.replacedWith[0].primary);
  CHECK(f.replacedWith[1].readOnly);

  auto pages = f.server.requests("/calendar/v3/calendars/me@gmail.com/events");
  REQUIRE(pages.size() == 2);
  CHECK(pages[0].param("singleEvents") == "true");
  CHECK(pages[0].param("orderBy") == "startTime");
  CHECK(pages[0].param("maxResults") == "2500");
  CHECK(pages[0].param("timeMin") == "2026-05-01T00:00:00.000Z");
  CHECK(pages[0].param("timeMax") == "2026-07-01T00:00:00.000Z");
  CHECK(pages[0].header("Authorization") == "Bearer tok");
  CHECK(pages[0].target.find("/calendars/me%40gmail.com/events?") != std::string::npos);
  CHECK(pages[1].param("pageToken") == "p2");
  CHECK(f.server.count("/calendar/v3/calendars/hidden@group/events") == 0);  // not visible

  const auto& events = f.applied.at("local-me@gmail.com");
  REQUIRE(events.size() == 3);
  CHECK(events[0].title == "Standup");
  CHECK(events[0].startMs == shiba::core::parseIsoString("2026-05-28T00:00:00.000Z"));
  CHECK(events[0].endMs - events[0].startMs == 15 * 60 * 1000);
  CHECK(events[0].reminderMinutes == std::vector<int>{10});
  CHECK(events[0].color.value_or("") == "red");
  CHECK(events[1].cancelled);
  CHECK(events[2].allDay);
  CHECK(events[2].title == "(No title)");
  CHECK(events[2].startMs == shiba::core::fromLocal(2026, 4, 29));
  CHECK(events[2].endMs == shiba::core::fromLocal(2026, 4, 30));
  CHECK(events[2].reminderMinutes == std::vector<int>{5, 30});
}

TEST_CASE("google: a 401 forces one refresh and retries") {
  GoogleFixture f;
  f.connected("revoked-early", f.clock() + 3600'000);
  f.server.on("GET", "/calendar/v3/users/me/calendarList", [](const httplib::Request& req, httplib::Response& res) {
    if (req.get_header_value("Authorization") != "Bearer renewed") {
      res.status = 401;
      res.set_content(R"({"error":{"code":401,"message":"Invalid Credentials"}})", "application/json");
      return;
    }
    res.set_content(R"({"items":[]})", "application/json");
  });
  f.server.reply("POST", "/token", 200, R"({"access_token":"renewed","expires_in":3600})");
  auto client = f.make();
  auto st = client->sync(0, 1);
  CHECK_FALSE(st.message);
  CHECK(f.server.count("/token") == 1);
  CHECK(f.server.count("/calendar/v3/users/me/calendarList") == 2);

  // An API error surfaces Google's message as the transient error.
  f.server.reply("GET", "/calendar/v3/users/me/calendarList", 403,
                 R"({"error":{"code":403,"message":"Calendar API has not been used in project"}})");
  st = client->sync(0, 1);
  CHECK(st.status == shiba::GoogleCalendarStatus::Error);
  CHECK(st.message.value_or("") == "Calendar API has not been used in project");
}

TEST_CASE("google: push pending edits; recreate when gone; delete treats 404/410 as done") {
  GoogleFixture f;
  f.connected("tok", f.clock() + 3600'000);
  shiba::CalendarCollection cal;
  cal.id = "c1";
  cal.googleId = "me@gmail.com";
  cal.source = shiba::CalendarSource::Google;
  f.calendars = {cal};
  shiba::CalendarEvent ev;
  ev.id = "ev1";
  ev.calendarId = "c1";
  ev.googleEventId = "g-old";
  ev.title = "Write";
  ev.startMs = shiba::core::parseIsoString("2026-05-28T01:00:00.000Z");
  ev.endMs = ev.startMs + 3600'000;
  ev.reminderMinutes = {15};
  shiba::CalendarRecurrence rec;
  rec.freq = shiba::CalendarRecurrenceFreq::Weekly;
  rec.interval = 2;
  rec.daysOfWeek = {3, 1, 1};
  ev.recurrence = rec;
  f.server.reply("PATCH", "/calendar/v3/calendars/me@gmail.com/events/g-old", 404, R"({"error":{"message":"Not Found"}})");
  f.server.reply("POST", "/calendar/v3/calendars/me@gmail.com/events", 200, R"({"id":"g-new","updated":"2026-05-28T00:00:00Z"})");
  auto client = f.make();
  GoogleWriteResult w = client->pushEvent(ev, "me@gmail.com");
  CHECK_FALSE(w.error);
  CHECK(w.googleEventId.value_or("") == "g-new");
  REQUIRE(f.synced.size() == 1);
  CHECK(std::get<1>(f.synced[0]) == "g-new");
  auto body = nlohmann::json::parse(f.server.requests("/calendar/v3/calendars/me@gmail.com/events").at(0).body);
  CHECK(body["summary"] == "Write");
  CHECK_FALSE(body.contains("description"));
  CHECK(body["start"] == nlohmann::json{{"dateTime", "2026-05-28T01:00:00.000Z"}, {"timeZone", "Asia/Tokyo"}});
  CHECK(body["recurrence"] == nlohmann::json::array({"RRULE:FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,WE"}));
  CHECK(body["reminders"] == nlohmann::json{{"useDefault", false}, {"overrides", {{{"method", "popup"}, {"minutes", 15}}}}});

  f.server.reply("DELETE", "/calendar/v3/calendars/me@gmail.com/events/g-new", 410, "");
  CHECK_FALSE(client->deleteRemoteEvent("me@gmail.com", "g-new"));
  f.server.reply("DELETE", "/calendar/v3/calendars/me@gmail.com/events/g-new", 500, R"({"error":{"message":"Backend Error"}})");
  CHECK(client->deleteRemoteEvent("me@gmail.com", "g-new").value_or("") == "Backend Error");
}

TEST_CASE("google: loopback OAuth sign-in end to end") {
  GoogleFixture f;
  f.server.on("POST", "/token", [](const httplib::Request&, httplib::Response& res) {
    res.set_content(R"({"access_token":"acc","refresh_token":"ref","expires_in":3600})", "application/json");
  });
  f.server.reply("GET", "/oauth2/v3/userinfo", 200, R"({"email":"me@gmail.com"})");
  std::string openedUrl, pageBody;
  int pageStatus = 0;
  std::thread browser;
  f.openUrl = [&](const std::string& url) {
    openedUrl = url;
    browser = std::thread([&, url] {
      std::string redirect, state;
      queryParam(url, "redirect_uri", redirect);
      queryParam(url, "state", state);
      HttpClient http;
      HttpResponse r = http.send(HttpRequest(HttpMethod::Get, redirect + "?state=" + formEncode(state) + "&code=auth-code-1"));
      pageStatus = r.status;
      pageBody = r.body;
    });
    return true;
  };
  auto client = f.make();
  shiba::GoogleCalendarState st = client->connect();
  if (browser.joinable()) browser.join();
  CHECK(st.status == shiba::GoogleCalendarStatus::Connected);
  CHECK(st.account.value_or("") == "me@gmail.com");
  CHECK(pageStatus == 200);
  CHECK(pageBody.find("Google Calendar connected") != std::string::npos);

  std::string v;
  REQUIRE(queryParam(openedUrl, "redirect_uri", v));
  CHECK(v.rfind("http://127.0.0.1:", 0) == 0);
  CHECK(v.size() > 30);
  CHECK(v.substr(v.size() - 15) == "/oauth2callback");
  CHECK(queryParam(openedUrl, "scope", v));
  CHECK(v == kGoogleScopes);
  CHECK(queryParam(openedUrl, "access_type", v));
  CHECK(v == "offline");
  CHECK(queryParam(openedUrl, "prompt", v));
  CHECK(v == "consent");
  CHECK(queryParam(openedUrl, "code_challenge_method", v));
  CHECK(v == "S256");
  std::string challenge;
  REQUIRE(queryParam(openedUrl, "code_challenge", challenge));

  auto tokenReq = f.server.requests("/token").at(0);
  std::string verifier, grant, code;
  REQUIRE(queryParam(tokenReq.body, "code_verifier", verifier));
  queryParam(tokenReq.body, "grant_type", grant);
  queryParam(tokenReq.body, "code", code);
  CHECK(grant == "authorization_code");
  CHECK(code == "auth-code-1");
  CHECK(base64UrlEncode(sha256Bytes(verifier)) == challenge);
  auto stored = nlohmann::json::parse(*f.secrets->getItem("google-calendar-token"));
  CHECK(stored["refreshToken"] == "ref");
  CHECK(stored["account"] == "me@gmail.com");
  CHECK(f.stored.account.value_or("") == "me@gmail.com");

  // Disconnect revokes (best effort) and clears local Google data.
  f.server.reply("POST", "/revoke", 200, "");
  st = client->disconnect();
  CHECK(st.status == shiba::GoogleCalendarStatus::Disconnected);
  CHECK(f.cleared);
  CHECK(f.server.requests("/revoke").at(0).body == "token=ref");
}

TEST_CASE("google: access_denied, state mismatch and timeout") {
  SUBCASE("access_denied names the Testing-mode fix") {
    GoogleFixture f;
    std::thread browser;
    f.openUrl = [&](const std::string& url) {
      browser = std::thread([url] {
        std::string redirect, state;
        queryParam(url, "redirect_uri", redirect);
        queryParam(url, "state", state);
        HttpClient().send(HttpRequest(HttpMethod::Get, redirect + "?error=access_denied&state=" + formEncode(state)));
      });
      return true;
    };
    auto st = f.make()->connect();
    if (browser.joinable()) browser.join();
    CHECK(st.status == shiba::GoogleCalendarStatus::Error);
    CHECK(st.message.value_or("") == kGoogleAccessDeniedMessage);
  }
  SUBCASE("a response for another request is discarded") {
    GoogleFixture f;
    std::thread browser;
    int status = 0;
    f.openUrl = [&](const std::string& url) {
      browser = std::thread([url, &status] {
        std::string redirect;
        queryParam(url, "redirect_uri", redirect);
        status = HttpClient().send(HttpRequest(HttpMethod::Get, redirect + "?code=x&state=forged")).status;
      });
      return true;
    };
    auto st = f.make()->connect();
    if (browser.joinable()) browser.join();
    CHECK(status == 400);
    CHECK(st.message.value_or("") == "OAuth state mismatch — the sign-in response was discarded.");
    CHECK(f.server.count("/token") == 0);
  }
  SUBCASE("nobody comes back") {
    GoogleFixture f;
    auto st = f.make(150)->connect();
    CHECK(st.message.value_or("") == "Timed out waiting for Google sign-in.");
    CHECK_FALSE(f.secrets->getItem("google-calendar-token"));
  }
  SUBCASE("no client configured") {
    GoogleFixture f;
    GoogleCalendarOptions o;
    GoogleCalendarClient c(std::make_shared<HttpClient>(), f.secrets, f.store(), o);
    auto st = c.connect();
    CHECK_FALSE(st.configured);
    CHECK(st.message.value_or("") == "No Google OAuth client is configured. Add a client ID in Settings to connect.");
    CHECK(c.setCredentials("  ", "").has_value());
    CHECK(c.setCredentials("mine.apps.googleusercontent.com", "") == std::nullopt);
    CHECK(c.getState().customCredentials);
  }
}

TEST_CASE("google: colour mapping and RRULE lines") {
  CHECK(nearestCalendarColor(std::string("#e67c73")) == "red");
  CHECK(nearestCalendarColor(std::string("#16a765")) == "green");
  CHECK(nearestCalendarColor(std::nullopt) == "indigo");
  CHECK(nearestCalendarColor(std::string("nonsense")) == "indigo");
  CHECK(googleEventColor(std::string("7")).value_or("") == "blue");
  CHECK_FALSE(googleEventColor(std::string("99")));
  shiba::CalendarRecurrence r;
  r.freq = shiba::CalendarRecurrenceFreq::Daily;
  r.untilMs = shiba::core::parseIsoString("2026-12-08T12:00:00.000Z");
  CHECK(toRRuleLines(r) == std::vector<std::string>{"RRULE:FREQ=DAILY;UNTIL=20261208T120000Z"});
  r.count = 5;
  CHECK(toRRuleLines(r) == std::vector<std::string>{"RRULE:FREQ=DAILY;COUNT=5"});
  CHECK(toRRuleLines(std::nullopt).empty());
}
