#include <doctest/doctest.h>

#include "mock_server.hpp"
#include "net_test_util.hpp"
#include "shiba/net/leaderboard.hpp"
#include "shiba/net/profile.hpp"
#include "shiba/net/supabase.hpp"

using namespace shiba::net;
using namespace shiba::test;

namespace {
struct Fixture {
  MockServer server;
  FakeClock clock;
  std::shared_ptr<MemoryKeyValueStore> storage = std::make_shared<MemoryKeyValueStore>();
  std::shared_ptr<SupabaseClient> client;
  Fixture() {
    client = makeClient(server, storage, clock);
    storeSession(*storage, *client, "user-jwt", "r", clock() / 1000 + 3600);
  }
};
}  // namespace

TEST_CASE("postgrest: upsert sends merge-duplicates, on_conflict and columns like postgrest-js") {
  Fixture f;
  f.server.reply("POST", "/rest/v1/coding_leaderboard", 201, "");
  nlohmann::json rows = nlohmann::json::array();
  rows.push_back({{"user_id", "user-1"}, {"language", "C++"}, {"all_time_ms", 5}});
  rows.push_back({{"user_id", "user-1"}, {"language", "Lua"}, {"all_time_ms", 7}});
  RestResult r = f.client->upsert("coding_leaderboard", rows, "user_id,language");
  CHECK(r.ok());
  CHECK(r.data.is_null());  // Prefer: return=minimal -> empty body
  auto log = f.server.requests("/rest/v1/coding_leaderboard");
  REQUIRE(log.size() == 1);
  const auto& req = log[0];
  CHECK(req.method == "POST");
  CHECK(req.header("Prefer") == "resolution=merge-duplicates");
  CHECK(req.header("Content-Type") == "application/json");
  CHECK(req.header("apikey") == "anon-key");
  CHECK(req.header("Authorization") == "Bearer user-jwt");
  CHECK(req.param("on_conflict") == "user_id,language");
  // nlohmann objects iterate keys in sorted order; postgrest-js uses first-seen order.
  CHECK(req.param("columns") == "\"all_time_ms\",\"language\",\"user_id\"");
  CHECK(nlohmann::json::parse(req.body) == rows);
}

TEST_CASE("postgrest: an object upsert has no columns parameter") {
  Fixture f;
  f.server.reply("POST", "/rest/v1/profiles", 201, "");
  CHECK(updateCountry(*f.client, "user-1", std::string("JP"), f.clock()).error == std::nullopt);
  auto req = f.server.requests("/rest/v1/profiles").at(0);
  CHECK_FALSE(req.hasParam("columns"));
  CHECK(req.param("on_conflict") == "id");
  auto body = nlohmann::json::parse(req.body);
  CHECK(body["id"] == "user-1");
  CHECK(body["country"] == "JP");
  CHECK(body.contains("updated_at"));
}

TEST_CASE("postgrest: select with eq filter and maybeSingle") {
  Fixture f;
  f.server.reply("GET", "/rest/v1/user_data", 200, R"([{"bundle":{"timers":[]},"total_tracked_ms":12,"updated_at":"x"}])");
  RestResult r = f.client->select("user_data", "bundle, total_tracked_ms, updated_at", {{"user_id", "user-1"}}, true);
  REQUIRE(r.ok());
  CHECK(r.data.is_object());
  CHECK(r.data["total_tracked_ms"] == 12);
  auto req = f.server.requests("/rest/v1/user_data").at(0);
  CHECK(req.param("select") == "bundle,total_tracked_ms,updated_at");
  CHECK(req.param("user_id") == "eq.user-1");
  CHECK(req.target.find("select=bundle%2Ctotal_tracked_ms%2Cupdated_at") != std::string::npos);

  f.server.reply("GET", "/rest/v1/user_data", 200, "[]");
  r = f.client->select("user_data", "bundle", {{"user_id", "user-1"}}, true);
  CHECK(r.ok());
  CHECK(r.data.is_null());

  f.server.reply("GET", "/rest/v1/user_data", 200, "[{},{}]");
  r = f.client->select("user_data", "bundle", {{"user_id", "user-1"}}, true);
  REQUIRE(r.error);
  CHECK(r.error->code == "PGRST116");
}

TEST_CASE("postgrest: errors, rpc and missing schema") {
  Fixture f;
  f.server.reply("POST", "/rest/v1/rpc/get_coding_leaderboard", 404,
                 R"({"code":"PGRST202","message":"Could not find the function public.get_coding_leaderboard"})");
  LeaderboardQuery q;
  q.category = "code";
  q.item = "C++";
  q.period = shiba::LeaderboardPeriod::Weekly;
  auto board = fetchLeaderboard(*f.client, q);
  CHECK_FALSE(board.error);  // missing schema = empty, not an error
  CHECK(board.value.empty());
  auto body = nlohmann::json::parse(f.server.requests("/rest/v1/rpc/get_coding_leaderboard").at(0).body);
  CHECK(body == nlohmann::json{{"p_language", "C++"}, {"p_country", nullptr}, {"p_period", "weekly"}, {"p_limit", 100}});

  f.server.reply("POST", "/rest/v1/rpc/get_app_leaderboard", 200,
                 R"([{"user_id":"u","username":"shiba","avatar_url":null,"country":"JP","ms":"42","rank":1}])");
  q.category = "games";
  q.item = "Minecraft";
  q.country = "JP";
  board = fetchLeaderboard(*f.client, q);
  REQUIRE(board.value.size() == 1);
  CHECK(board.value[0].ms == 42);
  CHECK(board.value[0].username.value_or("") == "shiba");
  CHECK_FALSE(board.value[0].avatarUrl);

  f.server.reply("POST", "/rest/v1/rpc/get_my_app_rank", 200, R"([{"rank":3,"ms":99}])");
  auto rank = fetchMyRank(*f.client, q);
  REQUIRE(rank.value);
  CHECK(rank.value->rank == 3);

  f.server.reply("POST", "/rest/v1/rpc/get_coding_leaderboard_countries", 500, R"({"code":"XX000","message":"boom"})");
  auto countries = fetchLeaderboardCountries(*f.client, "code");
  CHECK(countries.error.value_or("") == "boom");
}

TEST_CASE("leaderboard: only changed rows are pushed") {
  Fixture f;
  f.server.reply("POST", "/rest/v1/app_leaderboard", 201, "");
  std::vector<AppLeaderboardRow> rows{{"games", "Minecraft", 100, 10, "2026-12-08", 50, "2026-W50"},
                                      {"devtools", "VS Code", 200, 20, "2026-12-08", 60, "2026-W50"}};
  SentRows sent;
  CHECK(pushAppLeaderboard(*f.client, "user-1", rows, &sent).sentRows == 2);
  CHECK(pushAppLeaderboard(*f.client, "user-1", rows, &sent).sentRows == 0);
  CHECK(f.server.count("/rest/v1/app_leaderboard") == 1);
  rows[1].todayMs = 21;
  CHECK(pushAppLeaderboard(*f.client, "user-1", rows, &sent).sentRows == 1);
  auto log = f.server.requests("/rest/v1/app_leaderboard");
  REQUIRE(log.size() == 2);
  auto body = nlohmann::json::parse(log[1].body);
  REQUIRE(body.size() == 1);
  CHECK(body[0]["item"] == "VS Code");
  CHECK(body[0]["user_id"] == "user-1");
  CHECK(log[1].param("on_conflict") == "user_id,category,item");

  // A failed push leaves the cache alone so the row is retried.
  f.server.reply("POST", "/rest/v1/app_leaderboard", 500, R"({"message":"down"})");
  rows[0].todayMs = 11;
  CHECK(pushAppLeaderboard(*f.client, "user-1", rows, &sent).error.value_or("") == "down");
  f.server.reply("POST", "/rest/v1/app_leaderboard", 201, "");
  CHECK(pushAppLeaderboard(*f.client, "user-1", rows, &sent).sentRows == 1);
}

TEST_CASE("app icons: cache, missing table and contribution cooldown") {
  Fixture f;
  f.server.reply("GET", "/rest/v1/app_icons", 200, R"([{"item":"Minecraft","data_url":"data:image/png;base64,AA"}])");
  AppIconShare share(f.client, [&] { return f.clock(); });
  auto icons = share.fetchSharedAppIcons("games");
  CHECK(icons.at("Minecraft") == "data:image/png;base64,AA");
  share.fetchSharedAppIcons("games");
  CHECK(f.server.count("/rest/v1/app_icons") == 1);  // cached for 10 minutes
  CHECK(f.server.requests("/rest/v1/app_icons")[0].param("category") == "eq.games");

  f.server.reply("POST", "/rest/v1/rpc/contribute_app_icon", 200, "false");
  share.contributeAppIcons("games", {{"Minecraft", "x"}, {"Terraria", "data:t"}}, icons, "darwin");
  auto calls = f.server.requests("/rest/v1/rpc/contribute_app_icon");
  REQUIRE(calls.size() == 1);  // Minecraft already has a shared icon
  CHECK(nlohmann::json::parse(calls[0].body) ==
        nlohmann::json{{"p_category", "games"}, {"p_item", "Terraria"}, {"p_data_url", "data:t"}, {"p_platform", "darwin"}});
  share.contributeAppIcons("games", {{"Terraria", "data:t"}}, icons, "darwin");
  CHECK(f.server.count("/rest/v1/rpc/contribute_app_icon") == 1);  // cooling down
  f.clock.advance(5 * 60 * 1000 + 1);
  f.server.reply("POST", "/rest/v1/rpc/contribute_app_icon", 200, "true");
  share.contributeAppIcons("games", {{"Terraria", "data:t"}}, icons, "darwin");
  CHECK(f.server.count("/rest/v1/rpc/contribute_app_icon") == 2);
  f.clock.advance(60 * 60 * 1000);
  share.contributeAppIcons("games", {{"Terraria", "data:t"}}, icons, "darwin");
  CHECK(f.server.count("/rest/v1/rpc/contribute_app_icon") == 2);  // accepted: never again
}

TEST_CASE("storage: avatar upload headers and public URL") {
  Fixture f;
  f.server.reply("POST", "/storage/v1/object/avatars/user-1/avatar", 200, R"({"Key":"avatars/user-1/avatar","Id":"1"})");
  f.server.reply("POST", "/rest/v1/profiles", 201, "");
  AvatarUploadResult r = uploadAvatar(*f.client, "user-1", std::string("\x89PNG\0\1", 6), "image/png", 1234);
  CHECK_FALSE(r.error);
  CHECK(r.url.value_or("") == f.server.url() + "/storage/v1/object/public/avatars/user-1/avatar?t=1234");
  auto up = f.server.requests("/storage/v1/object/avatars/user-1/avatar").at(0);
  CHECK(up.header("x-upsert") == "true");
  CHECK(up.header("cache-control") == "max-age=3600");
  CHECK(up.header("content-type") == "image/png");
  CHECK(up.header("Authorization") == "Bearer user-jwt");
  CHECK(up.body == std::string("\x89PNG\0\1", 6));
  auto profile = nlohmann::json::parse(f.server.requests("/rest/v1/profiles").at(0).body);
  CHECK(profile["avatar_url"] == *r.url);
}

TEST_CASE("profile: fetch and username taken") {
  Fixture f;
  f.server.reply("GET", "/rest/v1/profiles", 200,
                 R"([{"id":"user-1","username":"shiba_1234abcd","avatar_url":null,"country":"PT","onboarded_at":null}])");
  shiba::Profile p = fetchProfile(*f.client, "user-1");
  CHECK(p.username.value_or("") == "shiba_1234abcd");
  CHECK(p.country.value_or("") == "PT");
  CHECK_FALSE(p.onboardedAt);
  f.server.reply("POST", "/rest/v1/profiles", 409, R"({"code":"23505","message":"duplicate key"})");
  CHECK(updateUsername(*f.client, "user-1", "  taken  ", 0).error.value_or("") == "That username is already taken.");
  CHECK(nlohmann::json::parse(f.server.requests("/rest/v1/profiles").at(1).body)["username"] == "taken");
  CHECK(completeOnboarding(*f.client, "user-1", "taken", std::nullopt, std::nullopt, 0).error.value_or("") == "taken");
}

TEST_CASE("profile: IP country lookup") {
  MockServer server;
  server.reply("GET", "/", 200, R"({"ip":"1.2.3.4","country":"jp"})");
  HttpClient http;
  CHECK(fetchCountryByIp(http, server.url() + "/").value_or("") == "JP");
  server.reply("GET", "/", 500, "");
  CHECK_FALSE(fetchCountryByIp(http, server.url() + "/"));
}
