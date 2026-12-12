// pages/Leaderboard.tsx + Leaderboard.css, leaderboard/leaderboardApi.ts,
// leaderboardUsage.ts and useLeaderboardAppIcons.ts.
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>

#include "../../accounts/accounts.hpp"
#include "../../accounts/styled_controls.hpp"
#include "../../widgets/util.hpp"
#include "../stats/app_icons.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/logic/leaderboard.hpp"
#include "shiba/core/logic/stats.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/encoding.hpp"
#include "shiba/net/leaderboard.hpp"
#include "shiba/platform/app_icons.hpp"
#include "shiba/ui/flags.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/services.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::leaderboard {
namespace {

using shiba::LeaderboardPeriod;

struct PeriodDef {
  LeaderboardPeriod key;
  const char* label;
};
constexpr PeriodDef kPeriods[] = {
    {LeaderboardPeriod::All, "All time"}, {LeaderboardPeriod::Weekly, "This week"}, {LeaderboardPeriod::Daily, "Today"}};

struct CategoryMeta {
  const char* title;
  const char* itemLabel;
  const char* noun;
};
CategoryMeta metaFor(const std::string& c) {
  if (c == "devtools") return {"Developer Tools", "Tool", "tool time"};
  if (c == "games") return {"Games", "Game", "game time"};
  return {"Code", "Language", "coding time"};
}
std::string parseCategory(const Route& r) {
  auto it = r.params.find("category");
  const std::string raw = it == r.params.end() ? "" : it->second;
  return raw == "devtools" || raw == "games" ? raw : "code";
}

// ---- Local usage (leaderboardUsage.ts), memoised for 60 s ----------------------------

constexpr int64_t kUsageTtlMs = 60 * 1000;
struct UsageCache {
  std::mutex m;
  std::vector<std::pair<std::string, core::AppItemUsage>> apps;
  TimeMs appsAt = -1;
  std::map<std::string, int64_t> code;  // lowercased language -> ms
  TimeMs codeAt = -1;
};
UsageCache& usageCache() {
  static UsageCache c;
  return c;
}

// Worker thread.
void ensureUsage(bool code, std::optional<core::LiveAppUsage> liveApp, std::optional<core::LiveCodingSession> liveCode) {
  UsageCache& c = usageCache();
  const TimeMs now = core::nowMs();
  {
    std::lock_guard<std::mutex> lock(c.m);
    if (code ? (c.codeAt >= 0 && now - c.codeAt < kUsageTtlMs) : (c.appsAt >= 0 && now - c.appsAt < kUsageTtlMs)) return;
  }
  auto db = app().db();
  core::StatsSources src;
  src.now = now;
  StatsQuery q;
  q.range = StatsRangeKey::All;
  if (code) {
    std::vector<CodingSession> coding;
    std::vector<ImportedCodingDay> imported;
    if (db) {
      coding = core::listCodingSessions(*db);
      imported = core::listImportedCodingDays(*db);
    }
    src.codingSessions = &coding;
    src.importedCodingDays = &imported;
    src.liveCoding = liveCode;
    const auto stats = core::getCodeStats(src, q);
    auto map = core::aggregateCodeItemUsage(stats.byLanguage);
    std::lock_guard<std::mutex> lock(c.m);
    c.code = std::move(map);
    c.codeAt = now;
  } else {
    std::vector<AppUsageSession> sessions;
    if (db) sessions = core::listAppUsageSessions(*db);
    src.appUsageSessions = &sessions;
    src.liveApp = liveApp;
    const auto stats = core::getStats(
        src, q, [](const std::string&, const Opt<std::string>&) -> Opt<std::string> { return std::nullopt; }, false);
    auto apps = core::aggregateAppItemUsage(stats.appsAllTime);
    std::lock_guard<std::mutex> lock(c.m);
    c.apps = std::move(apps);
    c.appsAt = now;
  }
}

// ---- Page state ----------------------------------------------------------------------

struct PageState {
  int lastFrame = -10;
  bool debugApplied = false;
  std::string category;  // the category the scoped state belongs to
  uint64_t gen = 0;      // bumps on category change / remount: drops stale results

  std::vector<std::string> items, countries;
  std::string itemsKey;  // category|tick the items were requested for
  std::string item, country;
  LeaderboardPeriod period = LeaderboardPeriod::All;

  std::vector<LeaderboardEntry> entries;
  std::optional<net::MyRank> myRank;
  bool loading = false;
  std::optional<std::string> error;
  std::string listKey;  // the filter set last requested
  int refreshTick = 0;

  std::map<std::string, int64_t> usageMs;  // lowercased item -> ms
  bool usageReady = false;
  bool usageRequested = false;

  // Icons: local app paths (resolved through the Stats icon cache) and shared ones.
  std::map<std::string, std::string> localPaths;  // item -> app path
  std::map<std::string, std::shared_ptr<Texture>> sharedIcons;
  bool iconsRequested = false;
};
PageState g_lb;

bool screenshotData() { return accounts::screenshotMode(); }

void resetCategoryState() {
  g_lb.item.clear();
  g_lb.items.clear();
  g_lb.entries.clear();
  g_lb.myRank.reset();
  g_lb.error.reset();
  g_lb.loading = false;
  g_lb.itemsKey.clear();
  g_lb.listKey.clear();
  g_lb.usageMs.clear();
  g_lb.usageReady = false;
  g_lb.usageRequested = false;
  g_lb.localPaths.clear();
  g_lb.sharedIcons.clear();
  g_lb.iconsRequested = false;
  ++g_lb.gen;
}

void post(std::function<void()> fn) {
  core::MainQueue::instance().post([fn = std::move(fn)] {
    fn();
    requestRedraw();
  });
}

// In screenshot mode nothing goes to the network: the work runs inline.
void runWork(std::function<void()> fn) {
  if (screenshotData()) fn();
  else accounts::runAsync(std::move(fn));
}

// ---- Debug sample data -----------------------------------------------------------------

void applyDebugSample() {
  const std::string& d = accounts::debugState();
  if (!accounts::debugStateIs("leaderboard")) return;
  g_lb.items = g_lb.category == "code" ? std::vector<std::string>{"TypeScript", "Python", "C++", "Rust", "Go"}
               : g_lb.category == "games" ? std::vector<std::string>{"Minecraft", "Stardew Valley", "Hades"}
                                          : std::vector<std::string>{"VS Code", "Xcode", "Figma"};
  g_lb.countries = {"JP", "PT", "US", "BR"};
  g_lb.itemsKey = "debug";
  g_lb.usageReady = true;
  g_lb.item = g_lb.items.front();
  g_lb.listKey = "debug";
  if (d == "leaderboard.error") {
    g_lb.error = "Could not load the leaderboard: network request failed";
    return;
  }
  if (d == "leaderboard.empty") return;
  const char* names[] = {"CodeRonin", "pixel_shiba", "Mariana Costa", "SwiftShiba4821", "night owl", "kenta.dev",
                         "Lucas", "Anonymous"};
  const char* countries[] = {"JP", "PT", "BR", "JP", "US", "JP", "BR", ""};
  const int64_t ms[] = {412 * 3600000LL, 377 * 3600000LL + 1800000, 290 * 3600000LL, 251 * 3600000LL + 420000,
                        198 * 3600000LL, 121 * 3600000LL + 2400000, 64 * 3600000LL, 2 * 3600000LL + 1500000};
  for (int i = 0; i < 8; ++i) {
    LeaderboardEntry e;
    e.userId = i == 3 ? "00000000-0000-4000-8000-000000000001" : "user-" + std::to_string(i);
    if (i != 7) e.username = names[i];
    if (i == 3) e.avatarUrl = accounts::templateToken(2);
    else if (i == 1) e.avatarUrl = accounts::templateToken(4);
    if (*countries[i]) e.country = countries[i];
    e.ms = ms[i];
    e.rank = i + 1;
    g_lb.entries.push_back(e);
  }
  g_lb.myRank = net::MyRank{4, ms[3]};
}

// ---- Loading ---------------------------------------------------------------------------

void loadItems() {
  const std::string key = g_lb.category + "|" + std::to_string(g_lb.refreshTick);
  if (g_lb.itemsKey == key) return;
  g_lb.itemsKey = key;
  const uint64_t gen = g_lb.gen;
  const std::string category = g_lb.category;
  if (screenshotData()) return;  // no network: the lists stay empty
  accounts::runAsync([gen, category] {
    net::SupabaseClient* client = accounts::supabase();
    std::vector<std::string> items, countries;
    std::optional<std::string> error;
    if (!client) {
      error = "Account sync isn’t configured in this build.";
    } else {
      if (category == "code") {
        auto r = net::fetchCodingLeaderboardLanguages(*client);
        if (r.error) error = r.error;
        items = std::move(r.value);
      } else {
        for (const auto& it : category == "games" ? core::gamesCatalog() : core::devToolsCatalog())
          items.push_back(it.name);
      }
      auto c = net::fetchLeaderboardCountries(*client, category);
      if (c.error && !error) error = c.error;
      countries = std::move(c.value);
    }
    post([gen, items = std::move(items), countries = std::move(countries), error] {
      if (gen != g_lb.gen) return;
      if (error) {
        g_lb.error = error;
        return;
      }
      g_lb.items = items;
      g_lb.countries = countries;
    });
  });
}

void loadList() {
  if (g_lb.item.empty()) return;
  const std::string key = g_lb.category + "|" + g_lb.item + "|" + g_lb.country + "|" +
                          std::to_string(static_cast<int>(g_lb.period)) + "|" + std::to_string(g_lb.refreshTick);
  if (g_lb.listKey == key) return;
  g_lb.listKey = key;
  if (screenshotData()) return;
  g_lb.loading = true;
  g_lb.error.reset();
  const uint64_t gen = g_lb.gen;
  net::LeaderboardQuery q;
  q.category = g_lb.category;
  q.item = g_lb.item;
  if (!g_lb.country.empty()) q.country = g_lb.country;
  q.period = g_lb.period;
  q.limit = 100;
  accounts::runAsync([gen, key, q] {
    net::SupabaseClient* client = accounts::supabase();
    net::ApiResult<std::vector<LeaderboardEntry>> rows;
    net::ApiResult<std::optional<net::MyRank>> rank;
    if (!client) {
      rows.error = "Account sync isn’t configured in this build.";
    } else {
      rows = net::fetchLeaderboard(*client, q);
      if (!rows.error) rank = net::fetchMyRank(*client, q);
    }
    post([gen, key, rows = std::move(rows), rank = std::move(rank)] {
      if (gen != g_lb.gen || key != g_lb.listKey) return;
      g_lb.loading = false;
      if (rows.error || rank.error) {
        g_lb.error = rows.error ? rows.error : rank.error;
        return;
      }
      g_lb.entries = rows.value;
      g_lb.myRank = rank.value;
    });
  });
}

void loadUsage() {
  if (g_lb.usageRequested) return;
  g_lb.usageRequested = true;
  const uint64_t gen = g_lb.gen;
  const std::string category = g_lb.category;
  std::optional<core::LiveAppUsage> liveApp;
  std::optional<core::LiveCodingSession> liveCode;
  if (services().liveAppUsage) liveApp = services().liveAppUsage();
  if (services().liveCodingSession) liveCode = services().liveCodingSession();
  runWork([gen, category, liveApp, liveCode] {
    const bool code = category == "code";
    ensureUsage(code, liveApp, liveCode);
    std::map<std::string, int64_t> ms;
    std::map<std::string, std::string> paths;
    {
      UsageCache& c = usageCache();
      std::lock_guard<std::mutex> lock(c.m);
      if (code) {
        ms = c.code;
      } else {
        for (const auto& [item, u] : c.apps) {
          std::string lower = item;
          for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
          ms[lower] = u.ms;
          // The usage map spans both app categories: keep this board's items.
          const auto cat = core::categoryForItem(item);
          if (u.appPath && cat && category == core::toString(*cat)) paths[item] = *u.appPath;
        }
      }
    }
    post([gen, ms = std::move(ms), paths = std::move(paths)] {
      if (gen != g_lb.gen) return;
      g_lb.usageMs = ms;
      g_lb.usageReady = true;
      g_lb.localPaths = paths;
    });
  });
}

// "data:image/png;base64,...." -> bytes.
std::string decodeDataUrl(const std::string& url) {
  const auto comma = url.find(',');
  if (comma == std::string::npos || url.find(";base64") == std::string::npos) return {};
  static const std::string kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int8_t table[256];
  std::fill(std::begin(table), std::end(table), static_cast<int8_t>(-1));
  for (size_t i = 0; i < kAlphabet.size(); ++i) table[static_cast<unsigned char>(kAlphabet[i])] = static_cast<int8_t>(i);
  table[static_cast<unsigned char>('-')] = 62;
  table[static_cast<unsigned char>('_')] = 63;
  std::string out;
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = comma + 1; i < url.size(); ++i) {
    const int8_t v = table[static_cast<unsigned char>(url[i])];
    if (v < 0) continue;  // '=' padding, whitespace
    acc = (acc << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((acc >> bits) & 0xFF));
    }
  }
  return out;
}

const char* platformName() {
#if defined(__APPLE__)
  return "darwin";
#elif defined(_WIN32)
  return "win32";
#else
  return "linux";
#endif
}

// useLeaderboardAppIcons: shared icons underneath, local ones on top; anything
// local the server lacks is contributed back.
void loadIcons() {
  if (g_lb.category == "code" || g_lb.iconsRequested || !g_lb.usageReady) return;
  g_lb.iconsRequested = true;
  auto share = accounts::appIconShare();
  if (!share) return;
  const uint64_t gen = g_lb.gen;
  const std::string category = g_lb.category;
  const auto paths = g_lb.localPaths;
  accounts::runAsync([gen, category, paths, share] {
    const net::SharedIcons shared = share->fetchSharedAppIcons(category);
    std::map<std::string, std::string> bytes;
    for (const auto& [item, url] : shared) {
      std::string b = decodeDataUrl(url);
      if (!b.empty()) bytes[item] = std::move(b);
    }
    post([gen, bytes = std::move(bytes)] {
      if (gen != g_lb.gen) return;
      for (const auto& [item, b] : bytes)
        if (auto tex = Texture::fromMemory(reinterpret_cast<const unsigned char*>(b.data()), b.size()))
          g_lb.sharedIcons[item] = tex;
    });
    net::SharedIcons local;
    for (const auto& [item, path] : paths) {
      if (shared.count(item)) continue;  // only what the server lacks is offered
      if (auto png = platform::appIconPng(path)) {
        const std::string raw(png->begin(), png->end());
        local[item] = "data:image/png;base64," + net::base64Encode(raw);
      }
    }
    if (!local.empty()) share->contributeAppIcons(category, local, shared, platformName());
  });
}

std::shared_ptr<Texture> itemIcon(const std::string& it) {
  if (g_lb.category == "code") return languageIcon(it);
  auto lp = g_lb.localPaths.find(it);
  if (lp != g_lb.localPaths.end())
    if (auto tex = stats::appIconTexture(lp->second)) return tex;
  auto sh = g_lb.sharedIcons.find(it);
  return sh == g_lb.sharedIcons.end() ? nullptr : sh->second;
}

std::vector<std::string> sortedItems() {
  struct E {
    std::string it;
    size_t index;
    int64_t ms;
  };
  std::vector<E> v;
  for (size_t i = 0; i < g_lb.items.size(); ++i) {
    std::string lower = g_lb.items[i];
    for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    auto f = g_lb.usageMs.find(lower);
    v.push_back({g_lb.items[i], i, f == g_lb.usageMs.end() ? 0 : f->second});
  }
  std::stable_sort(v.begin(), v.end(), [](const E& a, const E& b) { return a.ms != b.ms ? a.ms > b.ms : a.index < b.index; });
  std::vector<std::string> out;
  for (auto& e : v) out.push_back(e.it);
  return out;
}

// ---- Drawing -----------------------------------------------------------------------------

void myRankCard(const CategoryMeta&) {
  const Tokens& t = tokens();
  beginCard("lb-myrank");
  const float innerW = ImGui::GetContentRegionAvail().x;
  const ImVec2 p(std::round(ImGui::GetCursorScreenPos().x), std::round(ImGui::GetCursorScreenPos().y));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  TextStyle label = t.type.heading;
  label.lineHeight = 1.5f;
  TextStyle scope = t.type.caption;
  scope.lineHeight = 1.5f;
  TextStyle rankSt = t.type.title;
  rankSt.color = t.accentText;
  rankSt.tabular = true;
  rankSt.lineHeight = 1.5f;
  TextStyle timeSt = t.type.statSmall;
  timeSt.color = t.textSecondary;
  timeSt.weight = 500;
  timeSt.lineHeight = 1.5f;
  TextStyle noneSt = t.type.body;
  noneSt.color = t.textTertiary;
  const float leftH = lineBox(label) + 3 + lineBox(scope);
  const float valueH = g_lb.myRank ? lineBox(rankSt) : lineBox(noneSt);
  const float h = std::max({leftH, valueH, g_lb.item.empty() ? 0.0f : 40.0f});

  // Right: the value block (flex-shrink 0).
  float valueW = 0;
  std::string rankText, timeText;
  if (g_lb.myRank) {
    rankText = "#" + std::to_string(g_lb.myRank->rank);
    timeText = formatDuration(static_cast<double>(g_lb.myRank->ms));
    valueW = textSize(rankText, rankSt).x + 12 + textSize(timeText, timeSt).x;
  } else {
    valueW = textSize("Not ranked yet", noneSt).x;
  }
  const float vx = std::round(p.x + innerW - valueW);
  if (g_lb.myRank) {
    const float ry = std::round(p.y + (h - lineBox(rankSt)) * 0.5f);
    drawText(dl, ImVec2(vx, ry), rankText, rankSt);
    // align-items: baseline (both 1.5 line boxes: baselines differ by the size gap).
    const float baseRank = ry + lineBox(rankSt) * 0.5f + rankSt.size * 0.35f;
    const float ty = std::round(baseRank - (lineBox(timeSt) * 0.5f + timeSt.size * 0.35f));
    drawText(dl, ImVec2(std::round(vx + textSize(rankText, rankSt).x + 12), ty), timeText, timeSt);
  } else {
    drawText(dl, ImVec2(vx, std::round(p.y + (h - lineBox(noneSt)) * 0.5f)), "Not ranked yet", noneSt);
  }

  float x = p.x;
  if (!g_lb.item.empty()) {
    if (auto icon = itemIcon(g_lb.item)) {
      // The item's icon on a soft accent tile.
      const float iy = std::round(p.y + (h - 40) * 0.5f);
      dl->AddRectFilled(ImVec2(x, iy), ImVec2(x + 40, iy + 40), t.accentSoft, t.radiusMd);
      drawImage(dl, *icon, ImVec2(x + 6, iy + 6), ImVec2(x + 34, iy + 34), ImageFit::Contain);
      x += 40 + 14 + 16;  // margin-right 14 + the flex gap
    }
  }
  const float leftW = std::max(0.0f, vx - 16 - x);
  const std::string countryLabel = g_lb.country.empty() ? "world" : core::countryName(g_lb.country);
  const std::string scopeLabel =
      (g_lb.country.empty() ? std::string("Worldwide · ") + g_lb.item : core::countryName(g_lb.country) + " · " + g_lb.item);
  std::string periodLabel;
  for (const auto& pd : kPeriods)
    if (pd.key == g_lb.period) periodLabel = pd.label;
  const float ly = std::round(p.y + (h - leftH) * 0.5f);
  drawText(dl, ImVec2(x, ly), ellipsize("Your " + countryLabel + " rank", leftW, label), label);
  drawText(dl, ImVec2(x, ly + lineBox(label) + 3), ellipsize(scopeLabel + " · " + periodLabel, leftW, scope), scope);
  ImGui::Dummy(ImVec2(innerW, h));
  endCard();
  gap(space::x4);
}

void filtersCard(const CategoryMeta& meta) {
  const Tokens& t = tokens();
  beginCard("lb-filters");
  const float innerW = ImGui::GetContentRegionAvail().x;
  const ImVec2 p(std::round(ImGui::GetCursorScreenPos().x), std::round(ImGui::GetCursorScreenPos().y));
  ImDrawList* dl = ImGui::GetWindowDrawList();

  const std::vector<std::string> sorted = sortedItems();
  std::vector<IconOption> itemOptions;
  for (const auto& it : sorted) itemOptions.push_back({it, it, itemIcon(it), ""});
  std::vector<IconOption> countryOptions;
  countryOptions.push_back({"", "All countries", nullptr, ""});
  for (const auto& c : g_lb.countries) countryOptions.push_back({c, core::countryName(c), nullptr, "", c});

  // .lb-filter: min-width 160, the trigger's intrinsic width otherwise.
  auto triggerWidth = [&](const std::string& label, bool hasIcon) {
    return 1 + 12 + (hasIcon ? 20 + 8 : 0) + textSize(label, t.type.body).x + 8 + 14 + 12 + 1;
  };
  const char* itemPlaceholder = g_lb.items.empty() ? "No data yet" : "Select…";
  const std::string itemLabel = g_lb.item.empty() ? itemPlaceholder : g_lb.item;
  const float itemW = std::round(std::max(160.0f, triggerWidth(itemLabel, !g_lb.item.empty() && itemIcon(g_lb.item) != nullptr)));
  const std::string countryLabel = g_lb.country.empty() ? "All countries" : core::countryName(g_lb.country);
  const float countryW = std::round(std::max(160.0f, triggerWidth(countryLabel, !g_lb.country.empty()) + 4));

  // formLabel()'s look, drawn in place.
  const TextStyle lab{12.5f, 550, t.textSecondary, 1.45f};
  const float triggerH = t.controlH;
  const float filterH = lineBox(lab) + 6 + triggerH;
  // The periods: the kit's segmented control (width measured as it lays out).
  std::vector<std::string> periodLabels;
  float periodsW = 2 * 3.0f;
  for (size_t i = 0; i < std::size(kPeriods); ++i) {
    periodLabels.emplace_back(kPeriods[i].label);
    periodsW += textSize(kPeriods[i].label, 12.5f, 600).x + 24.0f + (i ? 2.0f : 0.0f);
  }
  periodsW = std::ceil(periodsW);
  const float periodsH = t.controlHSm + 6.0f;
  const float refreshS = t.controlH;
  const float rightW = periodsW + 14 + refreshS;

  // Row 1: the two filters; the periods + refresh go right (margin-left: auto),
  // wrapping to their own row when they no longer fit.
  const bool wrap = itemW + 14 + countryW + 14 + rightW > innerW;
  const float rowH = wrap ? filterH : std::max(filterH, triggerH);

  auto filter = [&](float x, float w, const char* id, const char* label, std::string* value,
                    const std::vector<IconOption>& opts, bool disabled, const char* placeholder) {
    const float y = p.y + rowH - filterH;
    drawText(dl, ImVec2(x, y), label, lab);
    ImGui::SetCursorScreenPos(ImVec2(x, std::round(y + lineBox(lab) + 6)));
    ImGui::PushItemWidth(w);
    // iconSelect takes all available width: bound it with a group-sized region.
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    const float savedMax = win->WorkRect.Max.x, savedContent = win->ContentRegionRect.Max.x;
    win->WorkRect.Max.x = x + w;
    win->ContentRegionRect.Max.x = x + w;
    const bool changed = iconSelect(id, value, opts, disabled, placeholder);
    win->WorkRect.Max.x = savedMax;
    win->ContentRegionRect.Max.x = savedContent;
    ImGui::PopItemWidth();
    return changed;
  };
  filter(p.x, itemW, "##lb-item", meta.itemLabel, &g_lb.item, itemOptions, g_lb.items.empty(), itemPlaceholder);
  filter(p.x + itemW + 14, countryW, "##lb-country", "Country", &g_lb.country, countryOptions, false, nullptr);

  // .lb-periods: centred on the controls' row (bottom-aligned with the selects).
  const float ctrlY = wrap ? p.y + rowH + 14 : p.y + rowH - triggerH;
  const float px = std::round(p.x + innerW - rightW);
  {
    int current = 0;
    for (size_t i = 0; i < std::size(kPeriods); ++i)
      if (kPeriods[i].key == g_lb.period) current = static_cast<int>(i);
    ImGui::SetCursorScreenPos(ImVec2(px, std::round(ctrlY + (triggerH - periodsH) * 0.5f)));
    if (segmented("##lb-periods", &current, periodLabels)) g_lb.period = kPeriods[current].key;
  }

  // .lb-refresh (the "↻" glyph is drawn with the Restart icon): a secondary
  // icon button, 34px.
  {
    const ImVec2 rmin(px + periodsW + 14, ctrlY);
    ImGui::SetCursorScreenPos(rmin);
    const accounts::BoxState s = accounts::boxButton("##lb-refresh", ImVec2(refreshS, refreshS));
    const ImGuiID rid = ImGui::GetID("##lb-refresh-hover");
    const detail::Interaction in = detail::interaction(rid, s.hovered, s.held);
    const ImVec2 rmax(rmin.x + refreshS, rmin.y + refreshS);
    drawShadow(dl, rmin, rmax, t.radiusMd, t.glassShadowNear);
    dl->AddRectFilled(rmin, rmax, detail::lerpColor(t.controlBg, t.controlBgHover, in.hover), t.radiusMd);
    if (in.press > 0) dl->AddRectFilled(rmin, rmax, withAlpha(t.fillPressed, in.press), t.radiusMd);
    drawInnerHighlight(dl, rmin, rmax, t.radiusMd, t.glassHighlight);
    dl->AddRect(rmin, rmax, detail::lerpColor(t.inputBorder, t.inputBorderHover, in.hover), t.radiusMd, 1.0f);
    const float is = 16.0f;
    drawIcon(dl, IconId::Restart, ImVec2(rmin.x + (refreshS - is) * 0.5f, rmin.y + (refreshS - is) * 0.5f), is,
             detail::lerpColor(t.textSecondary, t.textPrimary, in.hover));
    if (s.hovered) tooltip("Refresh");
    if (s.clicked) ++g_lb.refreshTick;
  }

  ImGui::SetCursorScreenPos(p);
  ImGui::Dummy(ImVec2(innerW, wrap ? rowH + 14 + triggerH : rowH));
  endCard();
  gap(space::x4);
}

void medal(ImDrawList* dl, ImVec2 c, int rank) {
  // 🥇🥈🥉 stand-in (no colour-emoji font): a ribboned disc with the place number.
  static const char* kTop[] = {"#ffe27a", "#e9e9ef", "#f0b27a"};
  static const char* kBottom[] = {"#e0a800", "#a6a6b2", "#c46f2a"};
  static const char* kRibbon[] = {"#3b82f6", "#ef4444", "#22c55e"};
  const int i = rank - 1;
  const float r = 9.0f;
  dl->AddTriangleFilled(ImVec2(c.x - 7, c.y - 13), ImVec2(c.x - 1, c.y - 13), ImVec2(c.x - 3, c.y - 4), hex(kRibbon[i]));
  dl->AddTriangleFilled(ImVec2(c.x + 1, c.y - 13), ImVec2(c.x + 7, c.y - 13), ImVec2(c.x + 3, c.y - 4), hex(kRibbon[i]));
  const ImVec2 mc(c.x, c.y + 2);
  dl->AddCircleFilled(mc, r, hex(kBottom[i]), 32);
  dl->AddCircleFilled(ImVec2(mc.x - 0.5f, mc.y - 0.8f), r - 1.6f, hex(kTop[i]), 32);
  const std::string n = std::to_string(rank);
  const TextStyle st{10.5f, 800, mix(hex(kBottom[i]), IM_COL32_BLACK, 0.6f), 1.2f};
  const ImVec2 ts = textSize(n, 10.5f, 800);
  drawText(dl, ImVec2(mc.x - ts.x * 0.5f, mc.y - lineBox(st) * 0.5f), n, st);
}

void entryRow(const LeaderboardEntry& e, const std::string& myId) {
  const Tokens& t = tokens();
  const float w = ImGui::GetContentRegionAvail().x;
  const float h = 34 + 20 + 2;
  const ImVec2 p(std::round(ImGui::GetCursorScreenPos().x), std::round(ImGui::GetCursorScreenPos().y));
  ImGui::Dummy(ImVec2(w, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 min = p, max(p.x + w, p.y + h);
  const bool isMe = !myId.empty() && e.userId == myId;
  const std::string name = e.username && !e.username->empty() ? *e.username : "Anonymous";
  const float r = t.radiusMd;

  // Background + outline (.lb-row, podium accents, --me): fills, not glass (the
  // rows sit inside the list card's glass).
  ImU32 border = t.hairline;
  if (e.rank >= 1 && e.rank <= 3) {
    // Podium: a soft metal wash from the left (gold, silver, bronze).
    static const ImU32 a[] = {rgba(255, 196, 0, 0.20f), rgba(150, 160, 178, 0.22f), rgba(205, 127, 50, 0.20f)};
    static const ImU32 bd[] = {rgba(212, 160, 23, 0.45f), rgba(140, 148, 162, 0.45f), rgba(180, 110, 45, 0.42f)};
    dl->AddRectFilled(min, max, t.fillSubtle, r);
    accounts::fillGradient(dl, min, max, r, 100.0f, a[e.rank - 1], setAlpha(a[e.rank - 1], 0.0f));
    border = bd[e.rank - 1];
  } else {
    dl->AddRectFilled(min, max, t.fillSubtle, r);
  }
  if (isMe) {
    dl->AddRectFilled(min, max, t.accentSoft, r);
    border = setAlpha(t.accentText, 0.55f);
  }
  dl->AddRect(min, max, border, r, 1.0f);

  const float cy = p.y + h * 0.5f;
  float x = p.x + 1 + 14;
  // Rank column (44px, centred).
  if (e.rank >= 1 && e.rank <= 3) {
    medal(dl, ImVec2(x + 22, cy), e.rank);
  } else {
    const std::string rs = "#" + std::to_string(e.rank);
    TextStyle st = t.type.statSmall;
    st.size = t.type.body.size;
    st.color = t.textTertiary;
    st.lineHeight = 1.5f;
    drawText(dl, ImVec2(std::round(x + 22 - textSize(rs, st).x * 0.5f), std::round(cy - lineBox(st) * 0.5f)), rs, st);
  }
  x += 44 + 12;
  // Avatar (36px column, 34px circle).
  {
    const ImVec2 c(x + 17, cy);
    dl->AddCircleFilled(c, 17, t.accentSoft, 40);
    if (auto tex = accounts::avatarTexture(e.avatarUrl)) {
      drawImage(dl, *tex, ImVec2(c.x - 17, c.y - 17), ImVec2(c.x + 17, c.y + 17), ImageFit::Cover, 17.0f);
    } else {
      const std::string ini = accounts::initials(name);
      TextStyle st = t.type.caption;
      st.weight = 700;
      st.color = detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f);  // ink on accentSoft
      st.lineHeight = 1.5f;
      drawText(dl, ImVec2(std::round(c.x - textSize(ini, st).x * 0.5f), std::round(c.y - lineBox(st) * 0.5f)), ini, st);
    }
    dl->AddCircle(c, 17, t.hairline, 40, 1.0f);
  }
  x += 36 + 12;

  // Right side: time, then the country (auto columns).
  const bool podium = e.rank >= 1 && e.rank <= 3;
  const std::string time = formatDuration(static_cast<double>(e.ms));
  TextStyle timeSt = t.type.statSmall;
  if (!podium) {
    timeSt.size = t.type.body.size + 0.5f;
    timeSt.weight = 600;
  }
  timeSt.lineHeight = 1.5f;
  const float timeW = textSize(time, timeSt).x;
  const float right = p.x + w - 1 - 14;
  drawText(dl, ImVec2(std::round(right - timeW), std::round(cy - lineBox(timeSt) * 0.5f)), time, timeSt);
  float countryW = 0;
  if (e.country && e.country->size() == 2) {
    if (hasFlag(*e.country)) {
      countryW = kFlagW;
      const ImVec2 fmin(std::round(right - timeW - 12 - countryW), std::round(cy - kFlagH * 0.5f));
      drawFlag(dl, *e.country, fmin);
      if (ImGui::IsMouseHoveringRect(fmin, ImVec2(fmin.x + kFlagW, fmin.y + kFlagH)) && ImGui::IsWindowHovered())
        tooltip(core::countryName(e.country).c_str());
    }
  }
  if (countryW == 0 && e.country && e.country->size() == 2) {
    // No such flag: the ISO code on a small tag; hover shows the country name.
    std::string cc = *e.country;
    for (char& ch : cc) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    TextStyle st = t.type.label;
    st.size = 10.5f;
    st.letterSpacing = 0.4f;
    st.color = t.textSecondary;
    st.lineHeight = 1.2f;
    countryW = std::round(textSize(cc, st).x + 12);
    const ImVec2 tmin(std::round(right - timeW - 12 - countryW), std::round(cy - 9)), tmax(tmin.x + countryW, tmin.y + 18);
    dl->AddRectFilled(tmin, tmax, t.fillSubtle, t.radiusXs);
    dl->AddRect(tmin, tmax, t.hairline, t.radiusXs, 1.0f);
    drawText(dl, ImVec2(tmin.x + 6, std::round(cy - lineBox(st) * 0.5f)), cc, st);
    if (ImGui::IsMouseHoveringRect(tmin, tmax) && ImGui::IsWindowHovered()) tooltip(core::countryName(e.country).c_str());
  }
  const float nameRight = right - timeW - 12 - (countryW > 0 ? countryW : 0) - 12;

  // Name + "You" badge (1fr, ellipsis).
  TextStyle nameSt = t.type.subheading;
  nameSt.lineHeight = 1.5f;
  TextStyle yst = t.type.label;
  yst.size = 10.0f;
  yst.color = t.accentContrast;
  yst.lineHeight = 1.5f;
  const float youTextW = textSize("YOU", yst).x;
  float youW = 0;
  if (isMe) youW = 8 + youTextW + 12;
  const std::string shown = ellipsize(name, std::max(0.0f, nameRight - x - youW), nameSt);
  drawText(dl, ImVec2(x, std::round(cy - lineBox(nameSt) * 0.5f)), shown, nameSt);
  if (isMe) {
    const float bxp = std::round(x + textSize(shown, nameSt).x + 8);
    const float bw = std::round(youTextW + 12);
    const ImVec2 bmin(bxp, std::round(cy - (lineBox(yst) + 4) * 0.5f)), bmax(bxp + bw, bmin.y + std::round(lineBox(yst) + 4));
    fillAccentSheen(dl, bmin, bmax, t.radiusXs);
    drawText(dl, ImVec2(bmin.x + 6, bmin.y + 2), "YOU", yst);
  }
}

void listCard(const CategoryMeta& meta) {
  const Tokens& t = tokens();
  beginCard("lb-list");
  auto centred = [&](const std::string& s, ImU32 color) {
    gap(space::x2);
    TextStyle st = t.type.secondary;
    st.color = color;
    st.wrap = true;
    st.wrapWidth = ImGui::GetContentRegionAvail().x;
    st.align = 0.5f;
    text(s, st);
    gap(8);
  };
  if (g_lb.error) {
    centred(*g_lb.error, t.danger);
  } else if (g_lb.loading) {
    centred("Loading…", t.textSecondary);
  } else if (g_lb.entries.empty()) {
    emptyState("No entries yet",
               std::string("Nobody has tracked ") + meta.noun + " for this filter yet. Track some and check back!");
  } else {
    const std::string myId = accounts::profile().profile ? accounts::profile().profile->id : "";
    bool first = true;
    for (const auto& e : g_lb.entries) {
      if (!first) gap(space::x1_5);
      first = false;
      ImGui::PushID(e.userId.c_str());
      entryRow(e, myId);
      ImGui::PopID();
    }
  }
  endCard();
  gap(space::x4);
}

void drawLeaderboard(const Route& route) {
  const int frame = ImGui::GetFrameCount();
  const std::string category = parseCategory(route);
  if (frame - g_lb.lastFrame > 1) {
    // Remount: every piece of state starts over, as the React page does.
    const uint64_t gen = g_lb.gen;
    g_lb = PageState{};
    g_lb.gen = gen + 1;
    g_lb.category = category;
  }
  g_lb.lastFrame = frame;
  if (g_lb.category != category) {
    g_lb.category = category;
    resetCategoryState();
    g_lb.debugApplied = false;
  }
  if (!g_lb.debugApplied) {
    g_lb.debugApplied = true;
    applyDebugSample();
  }

  const CategoryMeta meta = metaFor(category);
  const bool signedIn = accounts::auth().status == net::AuthStatus::Authenticated;
  if (!signedIn) {
    pageHeader("Leaderboards", "See how your time stacks up.");
    beginCard("lb-signed-out");
    emptyState("Sign in to compete",
               "Leaderboards rank your tracked time against everyone else. Sign in to appear on the board and see your "
               "world rank.");
    endCard();
    gap(space::x4);
    return;
  }

  if (!accounts::debugStateIs("leaderboard")) {
    loadItems();
    loadUsage();
    loadIcons();
    // Default to the top item once usage has settled.
    if (g_lb.usageReady && g_lb.item.empty() && !g_lb.items.empty()) g_lb.item = sortedItems().front();
    loadList();
  }

  pageHeader(std::string(meta.title) + " leaderboard", std::string("Your tracked ") + meta.noun + ", ranked against the world.");
  myRankCard(meta);
  filtersCard(meta);
  listCard(meta);
}

}  // namespace
}  // namespace shiba::ui::leaderboard

SHIBA_SCREEN("leaderboard", shiba::ui::leaderboard::drawLeaderboard);
