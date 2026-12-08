// Golden tests for the time-zone independent ports: timeMath, catalogs,
// colours, countries, languages, usernames, syncBundle, ISO week keys,
// appCategory and heartbeat parsing. Run in both zones to prove independence.
#include "golden_util.hpp"

#include "shiba/core/app_categories.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/logic/code_tracker.hpp"
#include "shiba/core/logic/stats.hpp"
#include "shiba/core/logic/sync_bundle.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/time_util.hpp"

using namespace shiba;
using namespace shiba::core;
using golden::json;
using golden::optField;
using golden::same;

namespace {

json optJson(const std::optional<std::string>& s) { return s ? json(*s) : json(nullptr); }

void runCommon(const json& f, const std::string& zone) {
  const std::string z = " [" + zone + "]";

  for (const auto& c : f["timeMath"]) {
    const json& t = c["timer"];
    int64_t out = 0;
    if (c["kind"] == "elapsed") {
      out = currentElapsedMs(t["accumulatedMs"].get<int64_t>(), optField<int64_t>(t, "runningSince"), c["now"].get<int64_t>());
    } else {
      CountdownTimer ct;
      ct.remainingMs = t["remainingMs"].get<int64_t>();
      ct.endsAt = optField<int64_t>(t, "endsAt");
      ct.status = *fromString<CountdownTimerStatus>(t["status"].get<std::string>());
      out = currentRemainingMs(ct, c["now"].get<int64_t>());
    }
    same("timeMath", c["out"], out, c.dump() + z);
  }

  const json& colors = f["colors"];
  for (const auto& c : colors["hex"]) same("colors", c["out"], calendarColorHex(optField<std::string>(c, "key")), c.dump() + z);
  for (const auto& c : colors["nearest"]) same("colors", c["out"], nearestCalendarColor(optField<std::string>(c, "hex")), c.dump() + z);
  for (const auto& c : colors["google"]) same("colors", c["out"], optJson(googleEventColor(optField<std::string>(c, "id"))), c.dump() + z);

  const json& countriesF = f["countries"];
  {
    json list = json::array();
    for (const Country& c : countries()) list.push_back({{"code", c.code}, {"name", c.name}});
    same("countries", countriesF["list"], list, "list" + z);
  }
  for (const auto& c : countriesF["names"]) same("countries", c["out"], countryName(optField<std::string>(c, "code")), c.dump() + z);
  for (const auto& c : countriesF["flags"]) same("countries", c["out"], countryFlag(optField<std::string>(c, "code")), c.dump() + z);
  for (const auto& c : countriesF["locale"]) {
    same("countries", c["out"], optJson(countryFromLocaleTag(c["tag"].get<std::string>())), c.dump() + z);
  }

  const json& langs = f["languages"];
  {
    json list = json::array();
    for (const UiLanguage& l : uiLanguages()) {
      list.push_back({{"code", l.code}, {"name", l.name}, {"nativeName", l.nativeName}, {"flag", l.flag}});
    }
    same("languages", langs["list"], list, "list" + z);
  }
  for (const auto& c : langs["detect"]) {
    same("languages", c["out"], detectSystemLanguage(c["tags"].get<std::vector<std::string>>()), c.dump() + z);
  }
  for (const auto& c : langs["resolve"]) {
    same("languages", c["out"], resolveLanguage(optField<std::string>(c, "setting"), c["tags"].get<std::vector<std::string>>()),
         c.dump() + z);
  }
  for (const auto& c : langs["supported"]) same("languages", c["out"], isSupportedLanguage(optField<std::string>(c, "value")), c.dump() + z);

  const json& ext = f["languageExtensions"];
  {
    json map = json::array();
    for (const auto& [e, l] : extensionLanguageMap()) map.push_back(json::array({e, l}));
    same("languageExtensions", ext["map"], map, "map" + z);
  }
  for (const auto& c : ext["tracked"]) same("languageExtensions", c["out"], isTrackedLanguage(c["language"].get<std::string>()), c.dump() + z);
  for (const auto& c : ext["files"]) {
    same("languageExtensions", c["out"], languageForFile(c["file"].get<std::string>(), optField<std::string>(c, "fallback")),
         c.dump() + z);
  }

  const json& cat = f["catalog"];
  auto catalogJson = [](const std::vector<CatalogItem>& items) {
    json out = json::array();
    for (const auto& i : items) out.push_back({{"name", i.name}, {"aliases", i.aliases}});
    return out;
  };
  same("leaderboardCatalog", cat["devTools"], catalogJson(devToolsCatalog()), "devTools" + z);
  same("leaderboardCatalog", cat["games"], catalogJson(gamesCatalog()), "games" + z);
  for (const auto& c : cat["match"]) {
    // TS null and '' both mean "no app"; core-data's port takes a string_view.
    const auto m = matchAppToItem(optField<std::string>(c, "name").value_or(""));
    same("leaderboardCatalog", c["out"], m ? json{{"category", toString(m->category)}, {"item", m->item}} : json(nullptr),
         c.dump() + z);
  }
  for (const auto& c : cat["items"]) {
    const auto found = categoryForItem(c["item"].get<std::string>());
    same("leaderboardCatalog", c["out"], found ? json(toString(*found)) : json(nullptr), c.dump() + z);
  }

  for (const auto& c : f["usernames"]) {
    const std::vector<double> seq = c["random"].get<std::vector<double>>();
    size_t k = 0;
    same("usernames", c["out"], randomUsername([&] { return seq[k++]; }), c.dump() + z);
  }

  const json& sync = f["syncBundle"];
  for (const auto& c : sync["total"]) {
    auto sessions = [](const json& arr, auto proto) {
      std::vector<decltype(proto)> out;
      for (const auto& s : arr) {
        decltype(proto) v{};
        v.durationMs = s["durationMs"].get<int64_t>();
        out.push_back(v);
      }
      return out;
    };
    const json& b = c["bundle"];
    same("syncBundle", c["out"],
         computeTotalTrackedMs(sessions(b["timerSessions"], TimerSession{}), sessions(b["appUsageSessions"], AppUsageSession{}),
                               sessions(b["codingSessions"], CodingSession{})),
         "total" + z);
  }
  {
    AppSettings s;
    s.backgroundGradient = "sunset";
    s.font = FontChoice::Mono;
    s.textColor = "#fff";
    s.launchAtLogin = true;
    s.showTimerOverlay = false;
    s.language = "ja";
    const SyncedSettings p = pickSyncedSettings(s);
    same("syncBundle", sync["synced"],
         json{{"backgroundGradient", p.backgroundGradient}, {"font", shiba::toString(p.font)}, {"textColor", optJson(p.textColor)},
              {"language", optJson(p.language)}},
         "synced" + z);
  }
  for (const auto& c : sync["hasData"]) {
    DataBundle b;
    const json& in = c["bundle"];
    auto has = [&](const char* k) { return in.contains(k) && !in[k].empty(); };
    if (has("timers")) b.timers.resize(1);
    if (has("notes")) b.notes.resize(1);
    if (has("categories")) b.categories.resize(1);
    if (has("countdownTimers")) b.countdownTimers.resize(1);
    if (has("calendarEvents")) b.calendarEvents.resize(1);
    same("syncBundle", c["out"], bundleHasData(b), c.dump() + z);
  }

  for (const auto& c : f["isoWeeks"]) {
    const int64_t t = c["t"].get<int64_t>();
    same("isoWeekKey", c["week"], isoWeekKey(t), c.dump() + z);
    same("isoWeekKey", c["day"], utcDateKey(t), c.dump() + z);
  }

  const json& ac = f["appCategory"];
  for (const auto& c : ac["format"]) same("appCategory", c["out"], formatCategory(c["raw"].get<std::string>()), c.dump() + z);
  for (const auto& c : ac["resolve"]) {
    const auto explicitV = optField<std::string>(c, "explicit");
    const auto knownV = optField<std::string>(c, "known");
    const auto mdlsV = optField<std::string>(c, "mdls");
    const auto out = resolveAppCategory(
        c["appName"].get<std::string>(), optField<std::string>(c, "appPath"), true,
        [&](const std::string&) { return explicitV; }, [&](const std::string&) { return mdlsV; },
        [&](const std::string&) { return knownV; });
    same("appCategory", c["out"], optJson(out), c.dump() + z);
  }

  for (const auto& c : f["heartbeat"]) {
    const HeartbeatParseResult r = parseHeartbeatBody(c["body"].get<std::string>());
    const int status = r.ok ? 204 : 400;
    same("heartbeatParse", c["status"], status, c.dump() + z);
    if (!c["text"].is_null()) same("heartbeatParse", c["text"], r.error, c.dump() + z);
    json current = nullptr;
    if (r.ok) {
      CodeTracker tracker(nullptr);
      tracker.onHeartbeat(r.payload, 1'800'000'000'000);
      const auto live = tracker.currentCodingSession();
      current = {{"filePath", live->filePath}, {"fileName", live->fileName}, {"projectName", optJson(live->projectName)},
                 {"language", live->language}, {"startedAt", live->startedAt}};
    }
    same("heartbeatParse", c["current"], current, c.dump() + z);
  }
}

}  // namespace

TEST_CASE("golden: common ports (both zones)") {
  const json f = golden::loadFixture("common", "common");
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    runCommon(f, zone.tz);
  }
}
