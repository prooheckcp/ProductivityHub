#include "shiba/net/leaderboard.hpp"

#include <cctype>
#include <limits>

#include "shiba/core/time_util.hpp"

namespace shiba::net {

namespace {

constexpr int64_t kIconTtlMs = 10 * 60 * 1000;
constexpr int64_t kRetryCooldownMs = 5 * 60 * 1000;
constexpr int64_t kRetryNever = std::numeric_limits<int64_t>::max();

std::optional<std::string> optStr(const nlohmann::json& row, const char* key) {
  auto it = row.find(key);
  if (it == row.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

// Number(x ?? 0): PostgREST sends bigint as a number, sometimes as a string.
int64_t num(const nlohmann::json& row, const char* key) {
  auto it = row.find(key);
  if (it == row.end() || it->is_null()) return 0;
  if (it->is_number_integer()) return it->get<int64_t>();
  if (it->is_number()) return static_cast<int64_t>(it->get<double>());
  if (it->is_string()) {
    try {
      return static_cast<int64_t>(std::stod(it->get<std::string>()));
    } catch (...) {
      return 0;
    }
  }
  return 0;
}

shiba::LeaderboardEntry mapEntry(const nlohmann::json& row) {
  shiba::LeaderboardEntry e;
  e.userId = optStr(row, "user_id").value_or("");
  e.username = optStr(row, "username");
  e.avatarUrl = optStr(row, "avatar_url");
  e.country = optStr(row, "country");
  e.ms = num(row, "ms");
  e.rank = static_cast<int>(num(row, "rank"));
  return e;
}

nlohmann::json countryJson(const std::optional<std::string>& c) { return c ? nlohmann::json(*c) : nlohmann::json(nullptr); }

std::string errorText(const RestError& e) { return e.message.empty() ? e.details : e.message; }

template <class Row>
PushResult pushRows(SupabaseClient& client, const std::string& userId, const std::vector<Row>& rows, SentRows* sent,
                    const char* table, const char* onConflict, const char* label) {
  PushResult out;
  if (rows.empty()) return out;
  nlohmann::json changed = nlohmann::json::array();
  std::vector<std::pair<std::string, std::string>> changedKeys;
  for (const Row& row : rows) {
    nlohmann::json j = row.toJson(userId);
    std::string serialised = j.dump();
    if (sent) {
      auto it = sent->find(row.conflictKey());
      if (it != sent->end() && it->second == serialised) continue;
    }
    changedKeys.emplace_back(row.conflictKey(), serialised);
    changed.push_back(std::move(j));
  }
  if (changed.empty()) return out;
  RestResult r = client.upsert(table, changed, onConflict);
  if (r.error) {
    out.error = errorText(*r.error);
    (void)label;  // "[sync] leaderboard push failed (will retry)"
    return out;
  }
  if (sent)
    for (auto& [k, v] : changedKeys) (*sent)[k] = v;
  out.sentRows = static_cast<int>(changed.size());
  return out;
}

}  // namespace

nlohmann::json CodingLeaderboardRow::toJson(const std::string& userId) const {
  return {{"user_id", userId}, {"language", language}, {"all_time_ms", allTimeMs}, {"today_ms", todayMs},
          {"today_date", todayDate}, {"week_ms", weekMs}, {"week_key", weekKey}};
}

nlohmann::json AppLeaderboardRow::toJson(const std::string& userId) const {
  return {{"user_id", userId},   {"category", category},     {"item", item},       {"all_time_ms", allTimeMs},
          {"today_ms", todayMs}, {"today_date", todayDate}, {"week_ms", weekMs}, {"week_key", weekKey}};
}

PushResult pushCodingLeaderboard(SupabaseClient& client, const std::string& userId,
                                 const std::vector<CodingLeaderboardRow>& rows, SentRows* sent) {
  return pushRows(client, userId, rows, sent, "coding_leaderboard", "user_id,language", "leaderboard");
}

PushResult pushAppLeaderboard(SupabaseClient& client, const std::string& userId,
                              const std::vector<AppLeaderboardRow>& rows, SentRows* sent) {
  return pushRows(client, userId, rows, sent, "app_leaderboard", "user_id,category,item", "app leaderboard");
}

bool isMissingSchema(const RestError& error) {
  if (error.code == "PGRST202" || error.code == "PGRST205") return true;
  std::string m = error.message;
  for (char& c : m) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return m.find("could not find the function") != std::string::npos ||
         m.find("could not find the table") != std::string::npos;
}

const char* periodString(shiba::LeaderboardPeriod p) {
  switch (p) {
    case shiba::LeaderboardPeriod::All: return "all";
    case shiba::LeaderboardPeriod::Daily: return "daily";
    case shiba::LeaderboardPeriod::Weekly: return "weekly";
  }
  return "all";
}

ApiResult<std::vector<shiba::LeaderboardEntry>> fetchLeaderboard(SupabaseClient& client, const LeaderboardQuery& q) {
  ApiResult<std::vector<shiba::LeaderboardEntry>> out;
  RestResult r =
      q.category == kCategoryCode
          ? client.rpc("get_coding_leaderboard", {{"p_language", q.item}, {"p_country", countryJson(q.country)},
                                                  {"p_period", periodString(q.period)}, {"p_limit", q.limit}})
          : client.rpc("get_app_leaderboard", {{"p_category", q.category}, {"p_item", q.item},
                                               {"p_country", countryJson(q.country)},
                                               {"p_period", periodString(q.period)}, {"p_limit", q.limit}});
  if (r.error) {
    if (!isMissingSchema(*r.error)) out.error = errorText(*r.error);
    return out;
  }
  if (r.data.is_array())
    for (const auto& row : r.data) out.value.push_back(mapEntry(row));
  return out;
}

ApiResult<std::optional<MyRank>> fetchMyRank(SupabaseClient& client, const LeaderboardQuery& q) {
  ApiResult<std::optional<MyRank>> out;
  RestResult r = q.category == kCategoryCode
                     ? client.rpc("get_my_coding_rank", {{"p_language", q.item}, {"p_country", countryJson(q.country)},
                                                         {"p_period", periodString(q.period)}})
                     : client.rpc("get_my_app_rank", {{"p_category", q.category}, {"p_item", q.item},
                                                      {"p_country", countryJson(q.country)},
                                                      {"p_period", periodString(q.period)}});
  if (r.error) {
    if (!isMissingSchema(*r.error)) out.error = errorText(*r.error);
    return out;
  }
  const nlohmann::json* row = nullptr;
  if (r.data.is_array()) {
    if (!r.data.empty()) row = &r.data[0];
  } else if (r.data.is_object()) {
    row = &r.data;
  }
  if (!row || row->is_null()) return out;
  out.value = MyRank{static_cast<int>(num(*row, "rank")), num(*row, "ms")};
  return out;
}

ApiResult<std::vector<std::string>> fetchCodingLeaderboardLanguages(SupabaseClient& client) {
  ApiResult<std::vector<std::string>> out;
  RestResult r = client.rpc("get_coding_leaderboard_languages");
  if (r.error) {
    if (!isMissingSchema(*r.error)) out.error = errorText(*r.error);
    return out;
  }
  if (r.data.is_array())
    for (const auto& row : r.data) out.value.push_back(optStr(row, "language").value_or(""));
  return out;
}

ApiResult<std::vector<std::string>> fetchLeaderboardCountries(SupabaseClient& client, const std::string& category) {
  ApiResult<std::vector<std::string>> out;
  RestResult r = category == kCategoryCode ? client.rpc("get_coding_leaderboard_countries")
                                           : client.rpc("get_app_leaderboard_countries", {{"p_category", category}});
  if (r.error) {
    if (!isMissingSchema(*r.error)) out.error = errorText(*r.error);
    return out;
  }
  if (r.data.is_array())
    for (const auto& row : r.data) out.value.push_back(optStr(row, "country").value_or(""));
  return out;
}

// ---- AppIconShare ----

AppIconShare::AppIconShare(std::shared_ptr<SupabaseClient> client, Clock now) : client_(std::move(client)), now_(std::move(now)) {}

int64_t AppIconShare::now() const { return now_ ? now_() : core::nowMs(); }

SharedIcons AppIconShare::fetchSharedAppIcons(const std::string& category) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto hit = cache_.find(category);
    if (hit != cache_.end() && now() - hit->second.at < kIconTtlMs) return hit->second.icons;
  }
  std::lock_guard<std::mutex> fetchLock(fetchMutex_);
  {
    // Another caller may have filled the cache while this one waited.
    std::lock_guard<std::mutex> lock(mutex_);
    auto hit = cache_.find(category);
    if (hit != cache_.end() && now() - hit->second.at < kIconTtlMs) return hit->second.icons;
  }
  SharedIcons icons;
  RestResult r = client_->select("app_icons", "item, data_url", {{"category", category}});
  if (r.error) {
    // Offline / transient: local icons only, retry on the next call (not cached).
    if (!isMissingSchema(*r.error)) return icons;
  } else if (r.data.is_array()) {
    for (const auto& row : r.data) {
      auto item = optStr(row, "item");
      auto url = optStr(row, "data_url");
      if (item && url && !item->empty() && !url->empty()) icons[*item] = *url;
    }
  }
  std::lock_guard<std::mutex> lock(mutex_);
  cache_[category] = CacheEntry{icons, now()};
  return icons;
}

bool AppIconShare::mayAttempt(const std::string& key) {
  auto it = attempted_.find(key);
  if (it == attempted_.end()) return true;
  return it->second != kRetryNever && now() - it->second > kRetryCooldownMs;
}

void AppIconShare::contributeAppIcons(const std::string& category, const SharedIcons& local, const SharedIcons& shared,
                                      const std::string& platform) {
  for (const auto& [item, dataUrl] : local) {
    auto s = shared.find(item);
    if (s != shared.end() && !s->second.empty()) continue;
    const std::string key = category + "/" + item;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!mayAttempt(key)) continue;
      attempted_[key] = now();
    }
    RestResult r = client_->rpc("contribute_app_icon",
                                {{"p_category", category},
                                 {"p_item", item},
                                 {"p_data_url", dataUrl},
                                 {"p_platform", platform.empty() ? nlohmann::json(nullptr) : nlohmann::json(platform)}});
    if (!r.error && r.data.is_boolean() && r.data.get<bool>()) {
      std::lock_guard<std::mutex> lock(mutex_);
      attempted_[key] = kRetryNever;
      cache_.erase(category);  // the server has a new icon; refetch next time
    }
  }
}

}  // namespace shiba::net
