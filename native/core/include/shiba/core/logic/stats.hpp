// Ports of the stats aggregations in src/main/:
//   intervalDetail.ts, stats.ts, appDetailStats.ts, codeDetailStats.ts,
//   timerDetailStats.ts, homeSummary.ts and the pure part of appCategory.ts.
//
// In TypeScript these read the stores and the trackers directly. Here the app
// layer fills a StatsSources with pointers to store data (null = empty list)
// plus the trackers' live sessions and `now`, and every function is pure.
#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "shiba/core/logic/app_tracker.hpp"
#include "shiba/core/logic/code_tracker.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

struct StatsSources {
  TimeMs now = 0;  // Date.now()
  const std::vector<Timer>* timers = nullptr;
  const std::vector<TimerSession>* timerSessions = nullptr;
  const std::vector<AppUsageSession>* appUsageSessions = nullptr;
  const std::vector<CodingSession>* codingSessions = nullptr;
  const std::vector<ImportedCodingDay>* importedCodingDays = nullptr;
  const std::vector<Project>* projects = nullptr;
  const std::vector<Category>* categories = nullptr;
  const std::vector<Task>* tasks = nullptr;
  const std::vector<Note>* notes = nullptr;
  Opt<LiveAppUsage> liveApp;          // AppTracker::currentAppUsage()
  Opt<LiveCodingSession> liveCoding;  // CodeTracker::currentCodingSession()
};

// ---- intervalDetail.ts ---------------------------------------------------------

struct DetailInterval {
  TimeMs startedAt = 0;
  TimeMs endedAt = 0;
};

// Start of the window for a detail range; INT64_MIN stands for -Infinity ('all').
TimeMs rangeStartMs(AppDetailRange range, TimeMs now);

// Bucket a set of intervals for the requested range. 'today' buckets by hour,
// week/month by day, year/all by month. `totalMs` is always all-time regardless
// of range, so the modal can show "of which, this week" against a stable
// lifetime figure. `averageMsOut` receives the unrounded average (a double in
// TypeScript) while TimeDetail::averageMs is still an integer in models.hpp.
TimeDetail buildIntervalDetail(const std::vector<DetailInterval>& intervals, AppDetailRange range, TimeMs now,
                               double* averageMsOut = nullptr);

// ---- appCategory.ts (pure part) --------------------------------------------------

// Category for an app name / bundle path; the app layer implements it with the
// chain below plus a cache (see resolveAppCategory).
using AppCategoryResolver = std::function<Opt<std::string>(const std::string& appName, const Opt<std::string>& appPath)>;

// 'public.app-category.developer-tools' -> 'Developer-tools'
std::string formatCategory(const std::string& raw);
// getAppCategory's cache key.
std::string appCategoryCacheKey(const std::string& appName, const Opt<std::string>& appPath);
// getAppCategory without the cache and the process spawn:
//   1. the curated explicit map (lookupExplicitCategory, core-data),
//   2. if auto-detect is supported (macOS) and there is a path, the trimmed
//      output of `mdls -raw -name kMDItemAppStoreCategory <path>` (nullopt when
//      the command failed),
//   3. the known map (lookupKnownCategory, core-data).
Opt<std::string> resolveAppCategory(const std::string& appName, const Opt<std::string>& appPath,
                                    bool autoDetectSupported,
                                    const std::function<Opt<std::string>(const std::string&)>& explicitLookup,
                                    const std::function<Opt<std::string>(const std::string&)>& mdlsOutput,
                                    const std::function<Opt<std::string>(const std::string&)>& knownLookup);

// ---- stats.ts ------------------------------------------------------------------

// The single project bucket all imported history lands in — the daily WakaTime
// dump carries no project or file attribution.
inline constexpr const char* kImportedProjectLabel = "WakaTime (imported)";

struct CodeInterval {
  TimeMs startedAt = 0;
  TimeMs endedAt = 0;
  std::string language;
  Opt<std::string> projectName;
  std::string filePath;
  std::string fileName;
};

// Current display name for every timer id in the session log (live timers win
// over the most recent session's snapshot).
std::unordered_map<Id, std::string> resolveTimerNames(const StatsSources& src);

StatsResult getStats(const StatsSources& src, const StatsQuery& query, const AppCategoryResolver& categoryOf,
                     bool categorySupport);
TodoStatsResult getTodoStats(const StatsSources& src, const StatsQuery& query);
std::vector<CodeInterval> buildImportedIntervals(const StatsSources& src);
std::vector<CodeInterval> buildLiveCodeIntervals(const StatsSources& src);
CodeStatsResult getCodeStats(const StatsSources& src, const StatsQuery& query);

// ---- detail views ----------------------------------------------------------------

AppDetailResult getAppDetail(const StatsSources& src, const std::string& appName, AppDetailRange range);
LanguageDetailResult getLanguageDetail(const StatsSources& src, const std::string& language, AppDetailRange range);
TimerDetailResult getTimerDetail(const StatsSources& src, const Id& timerId, AppDetailRange range);

// ---- homeSummary.ts --------------------------------------------------------------

// `achievements` is describeAchievements(progress) (core-data's port).
HomeSummary getHomeSummary(const StatsSources& src, const std::vector<AchievementSummary>& achievements);

}  // namespace shiba::core
