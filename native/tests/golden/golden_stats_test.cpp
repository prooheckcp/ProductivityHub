// Golden tests for the stats ports: getStats (every range key, custom ranges,
// category filters), getTodoStats, getCodeStats, the app/timer/language detail
// views, buildIntervalDetail, getHomeSummary and the leaderboard aggregation,
// over a synthetic dataset of ~2,000 sessions spanning 15 months, per zone.
#include "golden_util.hpp"

#include <type_traits>

#include "shiba/core/logic/leaderboard.hpp"
#include "shiba/core/logic/stats.hpp"
#include "shiba/core/logic/sync_bundle.hpp"

using namespace shiba;
using namespace shiba::core;
using golden::json;
using golden::optField;
using golden::parse;
using golden::parseList;
using golden::same;
using golden::toJson;

namespace {

// TimeDetail::averageMs is a double in TypeScript. models.hpp decides the C++
// precision; convert the expected value the same way so the comparison is exact
// whichever type it has.
json fixAverage(json expected) {
  if (expected.is_object() && expected.contains("averageMs")) {
    using Avg = decltype(TimeDetail::averageMs);
    expected["averageMs"] = static_cast<Avg>(expected["averageMs"].get<double>());
  }
  return expected;
}

struct Dataset {
  std::vector<Timer> timers;
  std::vector<TimerSession> timerSessions;
  std::vector<AppUsageSession> appUsageSessions;
  std::vector<CodingSession> codingSessions;
  std::vector<ImportedCodingDay> importedCodingDays;
  std::vector<Project> projects;
  std::vector<Category> categories;
  std::vector<Task> tasks;
  std::vector<Note> notes;
  json categoryMap;
};

struct State {
  TimeMs now = 0;
  std::vector<Timer> timers;  // with this state's running timers
  Opt<LiveAppUsage> liveApp;
  Opt<LiveCodingSession> liveCoding;
};

StatsSources sourcesFor(const Dataset& d, const State& s) {
  StatsSources src;
  src.now = s.now;
  src.timers = &s.timers;
  src.timerSessions = &d.timerSessions;
  src.appUsageSessions = &d.appUsageSessions;
  src.codingSessions = &d.codingSessions;
  src.importedCodingDays = &d.importedCodingDays;
  src.projects = &d.projects;
  src.categories = &d.categories;
  src.tasks = &d.tasks;
  src.notes = &d.notes;
  src.liveApp = s.liveApp;
  src.liveCoding = s.liveCoding;
  return src;
}

json codingRowsJson(const std::vector<CodingLeaderboardRow>& rows) {
  json out = json::array();
  for (const auto& r : rows) {
    out.push_back({{"user_id", r.userId}, {"language", r.language}, {"all_time_ms", r.allTimeMs}, {"today_ms", r.todayMs},
                   {"today_date", r.todayDate}, {"week_ms", r.weekMs}, {"week_key", r.weekKey}});
  }
  return out;
}

json appRowsJson(const std::vector<AppLeaderboardRow>& rows) {
  json out = json::array();
  for (const auto& r : rows) {
    out.push_back({{"user_id", r.userId}, {"category", r.category}, {"item", r.item}, {"all_time_ms", r.allTimeMs},
                   {"today_ms", r.todayMs}, {"today_date", r.todayDate}, {"week_ms", r.weekMs}, {"week_key", r.weekKey}});
  }
  return out;
}

void runZone(const golden::Zone& zone) {
  const json f = golden::loadFixture(zone.dir, "stats");
  const std::string z = std::string(" [") + zone.tz + "]";
  const json& ds = f["dataset"];
  Dataset d;
  d.timers = parseList<Timer>(ds["timers"]);
  d.timerSessions = parseList<TimerSession>(ds["timerSessions"]);
  d.appUsageSessions = parseList<AppUsageSession>(ds["appUsageSessions"]);
  d.codingSessions = parseList<CodingSession>(ds["codingSessions"]);
  d.importedCodingDays = parseList<ImportedCodingDay>(ds["importedCodingDays"]);
  d.projects = parseList<Project>(ds["projects"]);
  d.categories = parseList<Category>(ds["categories"]);
  d.tasks = parseList<Task>(ds["tasks"]);
  d.notes = parseList<Note>(ds["notes"]);
  d.categoryMap = ds["categoryMap"];

  const AppCategoryResolver categoryOf = [&](const std::string& name, const Opt<std::string>&) -> Opt<std::string> {
    if (!d.categoryMap.contains(name) || d.categoryMap[name].is_null()) return std::nullopt;
    return d.categoryMap[name].get<std::string>();
  };

  std::map<std::string, State> states;
  for (const auto& s : f["states"]) {
    State st;
    st.now = s["now"].get<int64_t>();
    st.timers = d.timers;
    for (Timer& t : st.timers) t.runningSince = optField<int64_t>(s["running"], t.id.c_str());
    if (!s["liveApp"].is_null()) {
      st.liveApp = LiveAppUsage{s["liveApp"]["appName"], optField<std::string>(s["liveApp"], "appPath"),
                                s["liveApp"]["startedAt"]};
    }
    if (!s["liveCoding"].is_null()) {
      const json& l = s["liveCoding"];
      st.liveCoding = LiveCodingSession{l["filePath"], l["fileName"], optField<std::string>(l, "projectName"),
                                        l["language"], l["startedAt"]};
    }
    states[s["name"]] = std::move(st);
  }

  for (const auto& c : f["stats"]) {
    const State& st = states.at(c["state"]);
    const StatsQuery q = parse<StatsQuery>(c["query"]);
    same("stats.getStats", c["out"], toJson(getStats(sourcesFor(d, st), q, categoryOf, true)),
         c["state"].get<std::string>() + " " + c["query"].dump() + z);
  }
  for (const auto& c : f["todo"]) {
    const State& st = states.at(c["state"]);
    same("stats.getTodoStats", c["out"], toJson(getTodoStats(sourcesFor(d, st), parse<StatsQuery>(c["query"]))),
         c["state"].get<std::string>() + " " + c["query"].dump() + z);
  }
  for (const auto& c : f["code"]) {
    const State& st = states.at(c["state"]);
    same("stats.getCodeStats", c["out"], toJson(getCodeStats(sourcesFor(d, st), parse<StatsQuery>(c["query"]))),
         c["state"].get<std::string>() + " " + c["query"].dump() + z);
  }
  for (const auto& c : f["details"]) {
    const State& st = states.at(c["state"]);
    const StatsSources src = sourcesFor(d, st);
    const AppDetailRange range = *fromString<AppDetailRange>(c["range"].get<std::string>());
    const std::string name = c["name"];
    const std::string kind = c["kind"];
    json actual;
    if (kind == "app") actual = toJson(getAppDetail(src, name, range));
    if (kind == "timer") actual = toJson(getTimerDetail(src, name, range));
    if (kind == "language") actual = toJson(getLanguageDetail(src, name, range));
    same("stats.detail." + kind, fixAverage(c["out"]), actual,
         c["state"].get<std::string>() + " " + name + " " + c["range"].get<std::string>() + z);
  }
  for (const auto& c : f["intervalCases"]) {
    std::vector<DetailInterval> intervals;
    for (const auto& i : c["intervals"]) intervals.push_back({i["startedAt"], i["endedAt"]});
    const AppDetailRange range = *fromString<AppDetailRange>(c["range"].get<std::string>());
    double exactAverage = 0;
    const TimeDetail detail = buildIntervalDetail(intervals, range, c["now"], &exactAverage);
    const std::string label = c["now"].dump() + " " + c["range"].get<std::string>() + z;
    same("stats.intervalDetail", fixAverage(c["out"]), toJson(detail), label);
    same("stats.intervalDetail.exactAverage", c["out"]["averageMs"], exactAverage, label);
  }
  for (const auto& c : f["home"]) {
    const State& st = states.at(c["state"]);
    const auto achievements = parseList<AchievementSummary>(c["achievements"]);
    same("stats.homeSummary", c["out"], toJson(getHomeSummary(sourcesFor(d, st), achievements)),
         c["state"].get<std::string>() + z);
  }
  for (const auto& c : f["leaderboard"]) {
    const State& st = states.at(c["state"]);
    const std::string label = c["state"].get<std::string>() + z;
    same("leaderboard.codingRows", c["codingRows"], codingRowsJson(buildCodingLeaderboardRows("user-1", d.codingSessions, st.now)), label);
    same("leaderboard.appRows", c["appRows"], appRowsJson(buildAppLeaderboardRows("user-1", d.appUsageSessions, st.now)), label);

    const StatsSources src = sourcesFor(d, st);
    StatsQuery all;
    all.range = StatsRangeKey::All;
    const StatsResult stats = getStats(src, all, categoryOf, true);
    const CodeStatsResult code = getCodeStats(src, all);
    json appItems = json::array();
    for (const auto& [item, usage] : aggregateAppItemUsage(stats.appsAllTime)) {
      appItems.push_back(json::array({item, {{"appPath", usage.appPath ? json(*usage.appPath) : json(nullptr)}, {"ms", usage.ms}}}));
    }
    same("leaderboard.appItemUsage", c["appItemUsage"], appItems, label);
    same("leaderboard.codeItemUsage", c["codeItemUsage"], json(aggregateCodeItemUsage(code.byLanguage)), label);
    same("leaderboard.itemUsage", c["itemUsage"]["code"], json(leaderboardItemUsageMs("code", stats.appsAllTime, code.byLanguage)), label);
    same("leaderboard.itemUsage", c["itemUsage"]["devtools"],
         json(leaderboardItemUsageMs("devtools", stats.appsAllTime, code.byLanguage)), label);

    DataBundle bundle;
    bundle.timerSessions = d.timerSessions;
    bundle.appUsageSessions = d.appUsageSessions;
    bundle.codingSessions = d.codingSessions;
    int64_t expectedTotal = 0;
    for (const auto& s : d.timerSessions) expectedTotal += s.durationMs;
    for (const auto& s : d.appUsageSessions) expectedTotal += s.durationMs;
    for (const auto& s : d.codingSessions) expectedTotal += s.durationMs;
    same("syncBundle.totalTracked", expectedTotal, computeTotalTrackedMs(bundle), label);
  }
  {
    CodingSession other;
    other.language = "Other";
    other.durationMs = 5;
    AppUsageSession finder;
    finder.appName = "Finder";
    finder.durationMs = 5;
    const int pushes = static_cast<int>(!buildCodingLeaderboardRows("user-1", {other}, 0).empty()) +
                       static_cast<int>(!buildAppLeaderboardRows("user-1", {finder}, 0).empty());
    same("leaderboard.emptyPush", f["emptyPushes"], pushes, z);
  }
}

}  // namespace

TEST_CASE("golden: stats, details, home summary, leaderboard") {
  for (const auto& zone : golden::zones()) {
    golden::TzGuard guard(zone.tz);
    runZone(zone);
  }
}
