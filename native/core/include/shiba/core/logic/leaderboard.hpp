// Leaderboard aggregation:
//   - the local "my usage per item" maps of src/renderer/src/leaderboard/leaderboardUsage.ts
//   - the per-language / per-app rows pushLeaderboard / pushAppLeaderboard in
//     src/renderer/src/sync/syncEngine.ts build before upserting.
// Dates are computed in UTC so they line up exactly with the Postgres RPCs,
// which use `(now() at time zone 'utc')` and `to_char(..., 'IYYY"-W"IW')`.
// The ISO week key itself is core::isoWeekKey (time_util.hpp).
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

// What the user has locally tracked for one catalog item.
struct AppItemUsage {
  Opt<std::string> appPath;
  int64_t ms = 0;
};

// loadAppItemUsage(): catalog item name -> local app path + all-time ms, from
// getStats({range:'all'}).appsAllTime. appsAllTime is sorted by time desc, so the
// first path that maps to an item is the one the user actually spent their time
// in; times of several apps collapsing onto one item add up. Insertion order.
std::vector<std::pair<std::string, AppItemUsage>> aggregateAppItemUsage(const std::vector<StatsEntry>& appsAllTime);

// loadCodeItemUsage(): lowercased language -> all-time ms, from
// getCodeStats({range:'all'}).byLanguage.
std::map<std::string, int64_t> aggregateCodeItemUsage(const std::vector<CodeStatsEntry>& byLanguage);

// useLeaderboardItemUsage(category).ms: lowercased item name -> the user's own
// all-time ms. 'code' reads byLanguage, 'devtools'/'games' read appsAllTime (both
// app categories share one map, as in the TS).
std::map<std::string, int64_t> leaderboardItemUsageMs(const std::string& category,
                                                      const std::vector<StatsEntry>& appsAllTime,
                                                      const std::vector<CodeStatsEntry>& byLanguage);

struct CodingLeaderboardRow {
  std::string userId;
  std::string language;
  int64_t allTimeMs = 0;  // all_time_ms
  int64_t todayMs = 0;    // today_ms
  std::string todayDate;  // today_date, UTC 'YYYY-MM-DD'
  int64_t weekMs = 0;     // week_ms
  std::string weekKey;    // week_key, '2026-W29'
};

struct AppLeaderboardRow {
  std::string userId;
  std::string category;  // 'devtools' | 'games'
  std::string item;
  int64_t allTimeMs = 0;
  int64_t todayMs = 0;
  std::string todayDate;
  int64_t weekMs = 0;
  std::string weekKey;
};

// Per-language totals from coding sessions (all-time / today / this week). Only
// tracked languages are ranked. All languages are always written (today/week 0
// when nothing falls in the current window) so stale windows clear out. Empty
// result = nothing to push. Conflict key: language.
std::vector<CodingLeaderboardRow> buildCodingLeaderboardRows(const std::string& userId,
                                                             const std::vector<CodingSession>& codingSessions,
                                                             TimeMs now);

// App-usage sessions aggregated into (category, item) buckets; only apps in the
// curated catalog are ranked. Conflict key: "<category>|<item>".
std::vector<AppLeaderboardRow> buildAppLeaderboardRows(const std::string& userId,
                                                       const std::vector<AppUsageSession>& appUsageSessions,
                                                       TimeMs now);

}  // namespace shiba::core
