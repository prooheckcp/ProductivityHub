// Golden tests for the tracker state machines: the fixture replays a long
// sequence of foreground-app polls / heartbeats through the real TypeScript and
// records every emitted session and the live state after each step.
#include "golden_util.hpp"

#include <cstdio>

#include "shiba/core/logic/app_tracker.hpp"
#include "shiba/core/logic/code_tracker.hpp"

using namespace shiba;
using namespace shiba::core;
using golden::json;
using golden::optField;
using golden::same;
using golden::toJson;

namespace {

json optJson(const Opt<std::string>& s) { return s ? json(*s) : json(nullptr); }

std::function<std::string()> counterIds(int& counter) {
  return [&counter] {
    char buf[32];
    std::snprintf(buf, sizeof buf, "uuid-%04d", ++counter);
    return std::string(buf);
  };
}

void runZone(const golden::Zone& zone) {
  const json f = golden::loadFixture(zone.dir, "trackers");
  const std::string z = std::string(" [") + zone.tz + "]";

  {
    int ids = 0;
    std::vector<AppUsageSession> emitted;
    AppTracker tracker([&](const AppUsageSession& s) { emitted.push_back(s); }, counterIds(ids));
    int stepNo = 0;
    for (const auto& step : f["appTrace"]) {
      emitted.clear();
      const int64_t now = step["now"];
      if (step["type"] == "poll") {
        Opt<ActiveApp> active;
        if (!step["active"].is_null()) active = ActiveApp{step["active"]["name"], optField<std::string>(step["active"], "path")};
        const auto cur = tracker.currentAppUsage();
        // Same app still in front: exercise the event-driven tick path, which
        // must behave exactly like a TS poll that saw the same app.
        if (active && cur && cur->appName == active->name) {
          tracker.onTick(now);
        } else {
          tracker.onForegroundChanged(active, now);
        }
      } else {
        tracker.stop(now);
      }
      json sessions = json::array();
      for (const auto& s : emitted) sessions.push_back(toJson(s));
      const std::string label = "app step " + std::to_string(stepNo++) + z;
      same("trackers.app.sessions", step["sessions"], sessions, label);
      const auto cur = tracker.currentAppUsage();
      same("trackers.app.current", step["current"],
           cur ? json{{"appName", cur->appName}, {"appPath", optJson(cur->appPath)}, {"startedAt", cur->startedAt}}
               : json(nullptr),
           label);
    }
  }

  {
    int ids = 0;
    std::vector<CodingSession> emitted;
    std::vector<CodingSession> stored;
    CodeTracker tracker(
        [&](const CodingSession& s) {
          emitted.push_back(s);
          stored.push_back(s);
        },
        counterIds(ids));
    int stepNo = 0;
    for (const auto& step : f["codeTrace"]) {
      emitted.clear();
      const std::string type = step["type"];
      const int64_t now = step.contains("now") ? step["now"].get<int64_t>() : 0;
      json value = nullptr;
      if (type == "heartbeat") {
        const json& p = step["payload"];
        tracker.onHeartbeat(HeartbeatPayload{p["filePath"], p["fileName"], optField<std::string>(p, "projectName"), p["language"]},
                            now);
      } else if (type == "sweep") {
        tracker.onSweep(now);
      } else if (type == "stop") {
        tracker.stop(now);
      } else if (type == "reset") {
        tracker.reset();
      } else if (type == "last24h") {
        value = tracker.last24hCodingMs(stored, now);
      }
      const std::string label = "code step " + std::to_string(stepNo++) + " " + type + z;
      json sessions = json::array();
      for (const auto& s : emitted) sessions.push_back(toJson(s));
      same("trackers.code.sessions", step["sessions"], sessions, label);
      const auto cur = tracker.currentCodingSession();
      same("trackers.code.current", step["current"],
           cur ? json{{"filePath", cur->filePath},
                      {"fileName", cur->fileName},
                      {"projectName", optJson(cur->projectName)},
                      {"language", cur->language},
                      {"startedAt", cur->startedAt}}
               : json(nullptr),
           label);
      same("trackers.code.status", step["status"], toJson(tracker.status(51820)), label);
      if (type == "last24h") same("trackers.code.last24h", step["value"], value, label);
    }
  }
}

}  // namespace

TEST_CASE("golden: tracker state machines") {
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    runZone(zone);
  }
}
