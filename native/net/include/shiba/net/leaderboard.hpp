// Leaderboard API calls (src/renderer/src/leaderboard/leaderboardApi.ts), the
// leaderboard row upserts from syncEngine.ts, and the shared app-icon cache and
// contribution (appIconShare.ts). Aggregating sessions into rows is core-logic's
// job; this file only sends and reads rows.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::net {

// 'code' | 'devtools' | 'games' (appLeaderboardCatalog.ts LeaderboardCategory).
inline constexpr const char* kCategoryCode = "code";

// One coding_leaderboard row (user_id is added when sending).
struct CodingLeaderboardRow {
  std::string language;
  int64_t allTimeMs = 0;
  int64_t todayMs = 0;
  std::string todayDate;  // UTC 'YYYY-MM-DD'
  int64_t weekMs = 0;
  std::string weekKey;    // ISO week, '2026-W29'
  nlohmann::json toJson(const std::string& userId) const;
  std::string conflictKey() const { return language; }
};

// One app_leaderboard row.
struct AppLeaderboardRow {
  std::string category;  // 'devtools' | 'games'
  std::string item;
  int64_t allTimeMs = 0;
  int64_t todayMs = 0;
  std::string todayDate;
  int64_t weekMs = 0;
  std::string weekKey;
  nlohmann::json toJson(const std::string& userId) const;
  std::string conflictKey() const { return category + "|" + item; }
};

// Rows this session last sent successfully: conflict key -> serialised row.
using SentRows = std::map<std::string, std::string>;

struct PushResult {
  std::optional<std::string> error;
  int sentRows = 0;  // rows actually uploaded (0 when nothing changed)
};

// pushLeaderboard()/pushAppLeaderboard() minus the aggregation: upsert only the
// rows whose content differs from `sent` (all rows when `sent` is null), then
// record them as sent. No request at all when nothing changed.
PushResult pushCodingLeaderboard(SupabaseClient& client, const std::string& userId,
                                 const std::vector<CodingLeaderboardRow>& rows, SentRows* sent);
PushResult pushAppLeaderboard(SupabaseClient& client, const std::string& userId,
                              const std::vector<AppLeaderboardRow>& rows, SentRows* sent);

// PGRST202 (function not found) / PGRST205 (table not found): part of the
// schema isn't applied yet; treated as "no data" rather than an error.
bool isMissingSchema(const RestError& error);

struct LeaderboardQuery {
  std::string category;  // 'code' | 'devtools' | 'games'
  std::string item;
  std::optional<std::string> country;
  shiba::LeaderboardPeriod period = shiba::LeaderboardPeriod::All;
  int limit = 100;
};

template <class T>
struct ApiResult {
  T value{};
  std::optional<std::string> error;  // set when the TS function would throw
};

struct MyRank {
  int rank = 0;
  int64_t ms = 0;
};

const char* periodString(shiba::LeaderboardPeriod p);  // 'all' | 'daily' | 'weekly'

ApiResult<std::vector<shiba::LeaderboardEntry>> fetchLeaderboard(SupabaseClient& client, const LeaderboardQuery& query);
ApiResult<std::optional<MyRank>> fetchMyRank(SupabaseClient& client, const LeaderboardQuery& query);
// Code languages from the DB. For 'devtools' / 'games' the TS returns the
// curated catalog names (core-logic's catalogs), so callers use that instead.
ApiResult<std::vector<std::string>> fetchCodingLeaderboardLanguages(SupabaseClient& client);
ApiResult<std::vector<std::string>> fetchLeaderboardCountries(SupabaseClient& client, const std::string& category);

// ---- Shared app icons (appIconShare.ts) ----

using SharedIcons = std::map<std::string, std::string>;  // catalog item -> PNG data URL

class AppIconShare {
 public:
  explicit AppIconShare(std::shared_ptr<SupabaseClient> client, Clock now = {});
  // Icons other users contributed for a category; {} on any failure. Cached 10 min.
  SharedIcons fetchSharedAppIcons(const std::string& category);
  // Offers local icons the server lacks via contribute_app_icon. `platform` is
  // 'darwin' | 'win32' | 'linux' (process.platform), or empty for null.
  void contributeAppIcons(const std::string& category, const SharedIcons& local, const SharedIcons& shared,
                          const std::string& platform);

 private:
  int64_t now() const;
  bool mayAttempt(const std::string& key);
  std::shared_ptr<SupabaseClient> client_;
  Clock now_;
  std::mutex mutex_;
  std::mutex fetchMutex_;  // one fetch at a time stands in for the in-flight map
  struct CacheEntry {
    SharedIcons icons;
    int64_t at = 0;
  };
  std::map<std::string, CacheEntry> cache_;
  std::map<std::string, int64_t> attempted_;
};

}  // namespace shiba::net
