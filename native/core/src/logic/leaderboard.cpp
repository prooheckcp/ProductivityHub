#include "shiba/core/logic/leaderboard.hpp"

#include "logic/js_compat.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {

std::vector<std::pair<std::string, AppItemUsage>> aggregateAppItemUsage(const std::vector<StatsEntry>& appsAllTime) {
  js::OrderedMap<std::string, AppItemUsage> map;
  for (const StatsEntry& entry : appsAllTime) {
    const auto match = matchAppToItem(entry.label);  // core-data's port
    if (!match) continue;
    AppItemUsage* existing = map.get(match->item);
    if (!existing) {
      map.set(match->item, AppItemUsage{entry.appPath, entry.ms});
      continue;
    }
    existing->ms += entry.ms;
    if (!js::truthy(existing->appPath)) existing->appPath = entry.appPath;
  }
  return map.entries();
}

std::map<std::string, int64_t> aggregateCodeItemUsage(const std::vector<CodeStatsEntry>& byLanguage) {
  std::map<std::string, int64_t> map;
  for (const CodeStatsEntry& entry : byLanguage) map[js::asciiLower(entry.label)] = entry.ms;
  return map;
}

std::map<std::string, int64_t> leaderboardItemUsageMs(const std::string& category,
                                                      const std::vector<StatsEntry>& appsAllTime,
                                                      const std::vector<CodeStatsEntry>& byLanguage) {
  if (category == "code") return aggregateCodeItemUsage(byLanguage);
  std::map<std::string, int64_t> out;
  for (const auto& [item, usage] : aggregateAppItemUsage(appsAllTime)) out[js::asciiLower(item)] = usage.ms;
  return out;
}

std::vector<CodingLeaderboardRow> buildCodingLeaderboardRows(const std::string& userId,
                                                             const std::vector<CodingSession>& codingSessions,
                                                             TimeMs now) {
  const std::string todayStr = utcDateKey(now);
  const std::string weekKey = isoWeekKey(now);
  struct Totals {
    int64_t all = 0, today = 0, week = 0;
  };
  js::OrderedMap<std::string, Totals> map;
  for (const CodingSession& s : codingSessions) {
    const std::string language = js::trim(s.language);
    // Only rank languages we actually track (skip 'Other', raw languageIds, etc.)
    if (language.empty() || !isTrackedLanguage(language)) continue;
    Totals cur = map.get(language) ? *map.get(language) : Totals{};
    cur.all += s.durationMs;
    if (utcDateKey(s.startedAt) == todayStr) cur.today += s.durationMs;
    if (isoWeekKey(s.startedAt) == weekKey) cur.week += s.durationMs;
    map.set(language, cur);
  }
  std::vector<CodingLeaderboardRow> rows;
  for (const auto& [language, v] : map.entries()) {
    rows.push_back({userId, language, v.all, v.today, todayStr, v.week, weekKey});
  }
  return rows;
}

std::vector<AppLeaderboardRow> buildAppLeaderboardRows(const std::string& userId,
                                                       const std::vector<AppUsageSession>& appUsageSessions,
                                                       TimeMs now) {
  const std::string todayStr = utcDateKey(now);
  const std::string weekKey = isoWeekKey(now);
  struct Totals {
    std::string category, item;
    int64_t all = 0, today = 0, week = 0;
  };
  js::OrderedMap<std::string, Totals> map;
  for (const AppUsageSession& s : appUsageSessions) {
    const auto match = matchAppToItem(s.appName);
    if (!match) continue;
    const std::string category = toString(match->category);
    const std::string key = category + "|" + match->item;
    Totals cur = map.get(key) ? *map.get(key) : Totals{category, match->item};
    cur.all += s.durationMs;
    if (utcDateKey(s.startedAt) == todayStr) cur.today += s.durationMs;
    if (isoWeekKey(s.startedAt) == weekKey) cur.week += s.durationMs;
    map.set(key, cur);
  }
  std::vector<AppLeaderboardRow> rows;
  for (const auto& [key, v] : map.entries()) {
    rows.push_back({userId, v.category, v.item, v.all, v.today, todayStr, v.week, weekKey});
  }
  return rows;
}

}  // namespace shiba::core
