#include <doctest/doctest.h>

#include "mock_server.hpp"
#include "net_test_util.hpp"
#include "shiba/net/wakatime.hpp"

using namespace shiba::net;
using namespace shiba::test;

TEST_CASE("wakatime: start, poll until ready, finish through the edge function") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  storeSession(*storage, *client, "jwt", "r", clock() / 1000 + 3600);
  int polls = 0;
  server.on("POST", "/functions/v1/wakatime-import", [&](const httplib::Request& req, httplib::Response& res) {
    auto body = nlohmann::json::parse(req.body);
    const std::string action = body["action"];
    if (action == "start") {
      res.set_content(R"({"dumpId":"d1","percent":10})", "application/json");
    } else if (action == "poll") {
      ++polls;
      res.set_content(polls < 2 ? R"({"percent":60,"ready":false})" : R"({"percent":100,"ready":true})", "application/json");
    } else if (action == "finish") {
      res.set_content(R"({"days":[{"date":"2026-01-02","language":"C++","ms":3600000}],
        "summary":{"days":1,"totalMs":3600000,"skippedMs":5,"cutoffDate":"2026-03-01","importedAt":7,
        "topLanguages":[{"language":"C++","ms":3600000}]}})",
                      "application/json");
    }
  });
  WakaTimeOptions o;
  int64_t slept = 0;
  o.sleep = [&](int64_t ms) { slept += ms; };
  WakaTimeImportClient waka(client, storage, o);
  std::vector<double> progress;
  auto r = waka.runImport("waka_key", "2026-03-01", [&](const std::optional<std::string>&, double p) { progress.push_back(p); },
                          [] { return true; });
  REQUIRE(r.value);
  CHECK_FALSE(r.error);
  CHECK(r.value->days.size() == 1);
  CHECK(r.value->summary.totalMs == 3600000);
  CHECK(r.value->summary.topLanguages.at(0).language == "C++");
  CHECK(progress == std::vector<double>{10, 60, 100});
  CHECK(slept == 10000);
  auto log = server.requests("/functions/v1/wakatime-import");
  REQUIRE(log.size() == 4);
  CHECK(log[0].header("Authorization") == "Bearer jwt");
  CHECK(log[0].header("apikey") == "anon-key");
  CHECK(nlohmann::json::parse(log[0].body) ==
        nlohmann::json{{"action", "start"}, {"apiKey", "waka_key"}, {"firstTrackedDate", "2026-03-01"}});
  CHECK(nlohmann::json::parse(log[1].body) == nlohmann::json{{"action", "poll"}, {"apiKey", "waka_key"}, {"dumpId", "d1"}});
  CHECK(nlohmann::json::parse(log[3].body)["action"] == "finish");
}

TEST_CASE("wakatime: error detail from the function body, paused, key storage") {
  MockServer server;
  FakeClock clock;
  auto storage = std::make_shared<MemoryKeyValueStore>();
  auto client = makeClient(server, storage, clock);
  server.reply("POST", "/functions/v1/wakatime-import", 401, R"({"error":"Invalid API key"})");
  WakaTimeOptions o;
  o.sleep = [](int64_t) {};
  WakaTimeImportClient waka(client, storage, o);
  auto r = waka.runImport("bad", "2026-03-01", nullptr, [] { return true; });
  CHECK(r.error.value_or("") == "That key didn't work. Copy the whole key from wakatime.com/api-key and try again.");

  server.reply("POST", "/functions/v1/wakatime-import", 200, R"({"error":"already imported"})");
  CHECK(waka.fetchImportStatus().error.value_or("") ==
        "Your WakaTime history has already been imported — it can only be done once.");

  server.reply("POST", "/functions/v1/wakatime-import", 200, R"({"dumpId":null,"percent":0})");
  r = waka.runImport("k", "2026-03-01", nullptr, [] { return false; });
  CHECK(r.error.value_or("") == "paused");

  server.reply("POST", "/functions/v1/wakatime-import", 200, R"({"imported":true,"summary":{"days":3}})");
  auto s = waka.fetchImportStatus();
  REQUIRE(s.value);
  CHECK(s.value->imported);
  CHECK(s.value->summary->days == 3);

  waka.storeKeyForPendingImport("secret-key");
  CHECK(waka.readStoredKey().value_or("") == "secret-key");
  waka.clearStoredKey();
  CHECK_FALSE(waka.readStoredKey());

  CHECK(wakaTimeFriendlyMessage("Failed to send a request to the Edge Function").find("isn’t deployed") != std::string::npos);
  CHECK(wakaTimeFriendlyMessage("something else") == "something else");
}
