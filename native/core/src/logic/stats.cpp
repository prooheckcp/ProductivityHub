#include "shiba/core/logic/stats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "logic/js_compat.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {

namespace {

template <class T>
const std::vector<T>& orEmpty(const std::vector<T>* v) {
  static const std::vector<T> kEmpty;
  return v ? *v : kEmpty;
}

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
constexpr int64_t kHourMs = 60LL * 60 * 1000;
constexpr const char* kWeekdayLabels[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
constexpr const char* kMonthLabels[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

}  // namespace

// ---- intervalDetail.ts ---------------------------------------------------------
// The time-window breakdown shared by every "click a thing to see how its time
// spread out" view: apps, timers and coding languages. All three arrive as a
// list of intervals, so the bucketing, averaging and labelling live here once
// rather than being reimplemented per feature (which is how they'd drift).

namespace {

struct Slice {
  TimeMs start;
  int64_t ms;
};

// Split [startedAt, endedAt) into per-hour slices (UTC hour boundaries, as the
// TS does with Math.floor(cursor / HOUR_MS)).
std::vector<Slice> splitByHour(TimeMs startedAt, TimeMs endedAt) {
  std::vector<Slice> slices;
  TimeMs cursor = startedAt;
  while (cursor < endedAt) {
    TimeMs hourStart = cursor / kHourMs * kHourMs;
    if (cursor < 0 && cursor % kHourMs != 0) hourStart -= kHourMs;
    const TimeMs sliceEnd = std::min(endedAt, hourStart + kHourMs);
    slices.push_back({cursor, sliceEnd - cursor});
    cursor = sliceEnd;
  }
  return slices;
}

// Split [startedAt, endedAt) into per-local-day slices (handles past-midnight).
// Note: day end is startOfLocalDay + 24h, as in the TS, so on a DST day the
// slice boundary is an hour off midnight.
std::vector<Slice> splitByDay(TimeMs startedAt, TimeMs endedAt) {
  std::vector<Slice> slices;
  TimeMs cursor = startedAt;
  while (cursor < endedAt) {
    const TimeMs dayStart = startOfLocalDay(cursor);
    TimeMs sliceEnd = std::min(endedAt, dayStart + kDayMs);
    // Deviation from the TS, which loops forever here: inside the last hour of a
    // 25-hour (DST fall-back) day, dayStart + 24h is still the same day, the
    // slice is empty and the cursor never moves. Move to the next local midnight
    // instead. This only runs where the TS would have hung.
    if (sliceEnd <= cursor) sliceEnd = std::min(endedAt, addLocalDays(dayStart, 1));
    slices.push_back({cursor, sliceEnd - cursor});
    cursor = sliceEnd;
  }
  return slices;
}

std::string pad2(int v) {
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02d", v);
  return buf;
}

}  // namespace

TimeMs rangeStartMs(AppDetailRange range, TimeMs now) {
  switch (range) {
    case AppDetailRange::Today: return startOfLocalDay(now);
    case AppDetailRange::Week: return startOfLocalDay(now) - 6 * kDayMs;
    case AppDetailRange::Month: return startOfLocalDay(now) - 29 * kDayMs;
    case AppDetailRange::Year: return startOfLocalDay(now) - 364 * kDayMs;
    case AppDetailRange::All: return js::kNegInf;
  }
  return js::kNegInf;
}

TimeDetail buildIntervalDetail(const std::vector<DetailInterval>& intervals, AppDetailRange range, TimeMs now,
                               double* averageMsOut) {
  const TimeMs windowStart = rangeStartMs(range, now);

  int64_t totalMs = 0;
  for (const auto& interval : intervals) totalMs += std::max<int64_t>(0, interval.endedAt - interval.startedAt);

  js::OrderedMap<TimeMs, int64_t> dayMs;
  int64_t hourMs[24] = {};
  int64_t windowMs = 0;

  for (const auto& interval : intervals) {
    const TimeMs clampedStart =
        std::max(interval.startedAt, windowStart == js::kNegInf ? interval.startedAt : windowStart);
    if (clampedStart >= interval.endedAt) continue;
    if (range == AppDetailRange::Today) {
      for (const Slice& slice : splitByHour(clampedStart, interval.endedAt)) {
        if (slice.ms <= 0) continue;
        windowMs += slice.ms;
        hourMs[toLocal(slice.start).hour] += slice.ms;
      }
    } else {
      for (const Slice& slice : splitByDay(clampedStart, interval.endedAt)) {
        if (slice.ms <= 0) continue;
        windowMs += slice.ms;
        const TimeMs dayStart = startOfLocalDay(slice.start);
        const int64_t* existing = dayMs.get(dayStart);
        dayMs.set(dayStart, (existing ? *existing : 0) + slice.ms);
      }
    }
  }

  TimeDetail out;
  out.totalMs = totalMs;
  out.windowMs = windowMs;
  double averageMs = 0;

  if (range == AppDetailRange::Today) {
    out.breakdownTitle = "By hour";
    for (int hour = 0; hour < 24; ++hour) {
      out.breakdown.push_back({std::to_string(hour), pad2(hour) + "h", hourMs[hour]});
    }
    // Averaged over hours elapsed so far, not a flat 24 — at 9am a full-day
    // divisor would understate the morning by a factor of three.
    const double elapsed = static_cast<double>(now - startOfLocalDay(now)) / static_cast<double>(kHourMs);
    const double hoursElapsed = std::max(1.0, std::ceil(elapsed));
    averageMs = static_cast<double>(windowMs) / hoursElapsed;
    out.averageUnit = "hour";
  } else if (range == AppDetailRange::Week || range == AppDetailRange::Month) {
    out.breakdownTitle = "By day";
    const int days = range == AppDetailRange::Week ? 7 : 30;
    const TimeMs firstBucketDay = startOfLocalDay(now) - static_cast<int64_t>(days - 1) * kDayMs;
    for (int index = 0; index < days; ++index) {
      const TimeMs dayStart = firstBucketDay + index * kDayMs;
      const LocalTime date = toLocal(dayStart);
      const std::string label = range == AppDetailRange::Week
                                    ? std::string(kWeekdayLabels[date.weekday])
                                    : std::string(kMonthLabels[date.month]) + " " + std::to_string(date.day);
      const int64_t* ms = dayMs.get(dayStart);
      out.breakdown.push_back({std::to_string(dayStart), label, ms ? *ms : 0});
    }
    averageMs = static_cast<double>(windowMs) / days;
    out.averageUnit = "day";
  } else {
    out.breakdownTitle = "By month";
    struct Month {
      std::string label;
      int64_t ms;
      int sort;
    };
    js::OrderedMap<std::string, Month> monthly;
    for (const auto& [dayStart, ms] : dayMs.entries()) {
      const LocalTime date = toLocal(dayStart);
      const std::string key = std::to_string(date.year) + "-" + pad2(date.month + 1);
      const std::string label = range == AppDetailRange::Year
                                    ? std::string(kMonthLabels[date.month])
                                    : std::string(kMonthLabels[date.month]) + " " + std::to_string(date.year);
      if (Month* existing = monthly.get(key)) {
        existing->ms += ms;
      } else {
        monthly.set(key, Month{label, ms, date.year * 12 + date.month});
      }
    }
    std::vector<Month> months;
    for (auto& [k, m] : monthly.entries()) months.push_back(m);
    std::stable_sort(months.begin(), months.end(), [](const Month& a, const Month& b) { return a.sort < b.sort; });
    for (size_t index = 0; index < months.size(); ++index) {
      out.breakdown.push_back({std::to_string(index), months[index].label, months[index].ms});
    }
    // 'year' divides by a fixed 12; 'all' divides by months that actually have
    // data, so a long-dormant tracker isn't averaged down to nothing.
    averageMs = range == AppDetailRange::Year
                    ? static_cast<double>(windowMs) / 12
                    : static_cast<double>(windowMs) / static_cast<double>(std::max<size_t>(1, out.breakdown.size()));
    out.averageUnit = "month";
  }
  // TS numbers are doubles; models.hpp's TimeDetail::averageMs decides the precision.
  out.averageMs = static_cast<decltype(out.averageMs)>(averageMs);
  if (averageMsOut) *averageMsOut = averageMs;
  return out;
}

// ---- appCategory.ts ------------------------------------------------------------

std::string formatCategory(const std::string& raw) {
  const size_t dot = raw.rfind('.');
  std::string last = dot == std::string::npos ? raw : raw.substr(dot + 1);
  if (!last.empty() && last[0] >= 'a' && last[0] <= 'z') last[0] = static_cast<char>(last[0] - 'a' + 'A');
  return last;
}

std::string appCategoryCacheKey(const std::string& appName, const Opt<std::string>& appPath) {
  return appPath ? *appPath : "name:" + js::asciiLower(appName);
}

Opt<std::string> resolveAppCategory(const std::string& appName, const Opt<std::string>& appPath,
                                    bool autoDetectSupported,
                                    const std::function<Opt<std::string>(const std::string&)>& explicitLookup,
                                    const std::function<Opt<std::string>(const std::string&)>& mdlsOutput,
                                    const std::function<Opt<std::string>(const std::string&)>& knownLookup) {
  // Our curated map wins first: it's a deliberate override for apps whose OS
  // metadata is misleading (e.g. Safari declares itself "Productivity").
  Opt<std::string> category = explicitLookup ? explicitLookup(appName) : std::nullopt;
  if (!js::truthy(category) && autoDetectSupported && js::truthy(appPath)) {
    const Opt<std::string> raw = mdlsOutput ? mdlsOutput(*appPath) : std::nullopt;
    category = (js::truthy(raw) && *raw != "(null)") ? Opt<std::string>(formatCategory(*raw)) : std::nullopt;
  }
  // Last resort: games catalog + anything else the known-map recognizes.
  if (!js::truthy(category)) category = knownLookup ? knownLookup(appName) : std::nullopt;
  return category;
}

// ---- stats.ts ------------------------------------------------------------------

namespace {

// Points into the sources (and getStats' timer-name map), which outlive it: the
// app log holds 75k sessions on the owner's machine, and copying three strings
// per session cost more than the sums themselves.
struct Interval {
  const std::string* key;
  const std::string* label;
  TimeMs startedAt;
  TimeMs endedAt;
  const Opt<std::string>* appPath;
};

const Opt<std::string> kNoPath;

struct Range {
  TimeMs start;
  TimeMs end;
};

int64_t rangeSpanMs(StatsRangeKey key) {
  switch (key) {
    case StatsRangeKey::Day1: return 24LL * 60 * 60 * 1000;
    case StatsRangeKey::Day7: return 7LL * 24 * 60 * 60 * 1000;
    case StatsRangeKey::Day30: return 30LL * 24 * 60 * 60 * 1000;
    default: return -1;  // all
  }
}

Range resolveRange(const StatsQuery& query, TimeMs now) {
  if (query.range == StatsRangeKey::Custom) return {query.startMs.value_or(0), query.endMs.value_or(now)};
  const int64_t span = rangeSpanMs(query.range);
  return {span < 0 ? js::kNegInf : now - span, now};
}

int64_t overlapMs(TimeMs startedAt, TimeMs endedAt, TimeMs rangeStart, TimeMs rangeEnd) {
  const TimeMs clampedStart = std::max(startedAt, rangeStart);
  const TimeMs clampedEnd = std::min(endedAt, rangeEnd);
  return std::max<int64_t>(0, clampedEnd - clampedStart);
}

template <class T, class Less>
void stableSort(std::vector<T>& v, Less less) {
  std::stable_sort(v.begin(), v.end(), less);
}

std::vector<StatsEntry> sumByKey(const std::vector<Interval>& intervals, TimeMs rangeStart, TimeMs rangeEnd) {
  struct Total {
    std::string label;
    int64_t ms;
    Opt<std::string> appPath;
  };
  js::OrderedMap<std::string, Total> totals;
  for (const Interval& interval : intervals) {
    const int64_t ms = overlapMs(interval.startedAt, interval.endedAt, rangeStart, rangeEnd);
    if (ms <= 0) continue;
    if (Total* existing = totals.get(*interval.key)) {
      existing->ms += ms;
      if (!js::truthy(existing->appPath) && js::truthy(*interval.appPath)) existing->appPath = *interval.appPath;
    } else {
      totals.set(*interval.key, Total{*interval.label, ms, *interval.appPath});
    }
  }
  std::vector<StatsEntry> out;
  for (const auto& [key, v] : totals.entries()) {
    StatsEntry e;
    e.key = key;
    e.label = v.label;
    e.ms = v.ms;
    e.appPath = v.appPath;
    out.push_back(std::move(e));
  }
  stableSort(out, [](const StatsEntry& a, const StatsEntry& b) { return a.ms > b.ms; });
  return out;
}

std::vector<Interval> buildAppIntervals(const StatsSources& src) {
  std::vector<Interval> intervals;
  intervals.reserve(orEmpty(src.appUsageSessions).size() + 1);
  for (const AppUsageSession& s : orEmpty(src.appUsageSessions)) {
    intervals.push_back({&s.appName, &s.appName, s.startedAt, s.endedAt, &s.appPath});
  }
  if (src.liveApp) {
    intervals.push_back(
        {&src.liveApp->appName, &src.liveApp->appName, src.liveApp->startedAt, src.now, &src.liveApp->appPath});
  }
  return intervals;
}

std::vector<StatsEntry> attachCategories(std::vector<StatsEntry> entries, const AppCategoryResolver& categoryOf) {
  for (StatsEntry& e : entries) e.category = categoryOf ? categoryOf(e.label, e.appPath) : std::nullopt;
  return entries;
}

std::string categoryOrUncategorized(const StatsEntry& e) { return e.category ? *e.category : "Uncategorized"; }

std::vector<StatsEntry> buildCategoryBreakdown(const std::vector<StatsEntry>& apps) {
  js::OrderedMap<std::string, int64_t> totals;
  for (const StatsEntry& entry : apps) {
    const std::string category = categoryOrUncategorized(entry);
    const int64_t* cur = totals.get(category);
    totals.set(category, (cur ? *cur : 0) + entry.ms);
  }
  std::vector<StatsEntry> out;
  for (const auto& [key, ms] : totals.entries()) {
    StatsEntry e;
    e.key = key;
    e.label = key;
    e.ms = ms;
    out.push_back(std::move(e));
  }
  stableSort(out, [](const StatsEntry& a, const StatsEntry& b) { return a.ms > b.ms; });
  return out;
}

}  // namespace

std::unordered_map<Id, std::string> resolveTimerNames(const StatsSources& src) {
  std::unordered_map<Id, std::string> names;
  std::unordered_map<Id, TimeMs> latestSession;
  for (const TimerSession& session : orEmpty(src.timerSessions)) {
    const auto seen = latestSession.find(session.timerId);
    if (seen == latestSession.end() || session.endedAt > seen->second) {
      latestSession[session.timerId] = session.endedAt;
      names[session.timerId] = session.timerName;
    }
  }
  // Live timers win over any historical snapshot.
  for (const Timer& timer : orEmpty(src.timers)) names[timer.id] = timer.name;
  return names;
}

StatsResult getStats(const StatsSources& src, const StatsQuery& query, const AppCategoryResolver& categoryOf,
                     bool categorySupport) {
  const TimeMs now = src.now;
  const Range range = resolveRange(query, now);

  const auto timerNames = resolveTimerNames(src);
  std::vector<Interval> timerIntervals;
  for (const TimerSession& session : orEmpty(src.timerSessions)) {
    const auto it = timerNames.find(session.timerId);
    timerIntervals.push_back({&session.timerId, it != timerNames.end() ? &it->second : &session.timerName,
                              session.startedAt, session.endedAt, &kNoPath});
  }
  for (const Timer& timer : orEmpty(src.timers)) {
    if (timer.runningSince) timerIntervals.push_back({&timer.id, &timer.name, *timer.runningSince, now, &kNoPath});
  }

  const std::vector<Interval> appIntervals = buildAppIntervals(src);
  const std::vector<StatsEntry> apps = attachCategories(sumByKey(appIntervals, range.start, range.end), categoryOf);
  const std::vector<StatsEntry> appsAllTime = attachCategories(sumByKey(appIntervals, js::kNegInf, now), categoryOf);
  std::vector<StatsEntry> categories = buildCategoryBreakdown(apps);

  std::set<std::string> available;
  for (const StatsEntry& e : appsAllTime) available.insert(categoryOrUncategorized(e));

  StatsResult result;
  result.range = query.range;
  result.timers = sumByKey(timerIntervals, range.start, range.end);
  const bool filter = js::truthy(query.category);
  for (const StatsEntry& e : apps) {
    if (!filter || categoryOrUncategorized(e) == *query.category) result.apps.push_back(e);
  }
  for (const StatsEntry& e : appsAllTime) {
    if (!filter || categoryOrUncategorized(e) == *query.category) result.appsAllTime.push_back(e);
  }
  result.categories = std::move(categories);
  result.categorySupport = categorySupport;
  result.availableCategories.assign(available.begin(), available.end());
  return result;
}

TodoStatsResult getTodoStats(const StatsSources& src, const StatsQuery& query) {
  const Range range = resolveRange(query, src.now);

  std::unordered_map<Id, Id> categoryToProject;
  for (const Category& c : orEmpty(src.categories)) categoryToProject[c.id] = c.projectId;
  std::unordered_map<Id, std::string> projectNames;
  for (const Project& p : orEmpty(src.projects)) projectNames[p.id] = p.name;

  int finishedInRange = 0;
  js::OrderedMap<std::string, int> counts;
  for (const Task& task : orEmpty(src.tasks)) {
    if (task.status != TaskStatus::Finished || !task.statusChangedAt) continue;
    if (*task.statusChangedAt < range.start || *task.statusChangedAt > range.end) continue;
    ++finishedInRange;
    const auto it = categoryToProject.find(task.categoryId);
    const std::string projectId = it != categoryToProject.end() ? it->second : "unknown";
    const int* cur = counts.get(projectId);
    counts.set(projectId, (cur ? *cur : 0) + 1);
  }

  TodoStatsResult out;
  out.totalCompleted = finishedInRange;
  for (const auto& [projectId, count] : counts.entries()) {
    const auto it = projectNames.find(projectId);
    out.byProject.push_back({projectId, it != projectNames.end() ? it->second : "Unknown project", count});
  }
  stableSort(out.byProject, [](const TodoStatsEntry& a, const TodoStatsEntry& b) { return a.count > b.count; });
  return out;
}

namespace {

// Number(part) for the 'YYYY-MM-DD' pieces; nullopt for NaN. Whitespace-only or
// empty is 0, like JS.
Opt<int64_t> jsNumberInt(const std::string& raw) {
  const std::string s = js::trim(raw);
  if (s.empty()) return 0;
  size_t i = 0;
  bool neg = false;
  if (s[0] == '+' || s[0] == '-') {
    neg = s[0] == '-';
    i = 1;
  }
  if (i >= s.size()) return std::nullopt;
  int64_t v = 0;
  for (; i < s.size(); ++i) {
    if (s[i] < '0' || s[i] > '9') return std::nullopt;
    v = v * 10 + (s[i] - '0');
    if (v > 1000000000) return std::nullopt;
  }
  return neg ? -v : v;
}

}  // namespace

// Imported data is stored per (day, language) with no clock times, so to reuse
// the existing overlap-based aggregation we lay each day's languages end to end
// starting at that day's local midnight. Exact placement doesn't matter — only
// that every interval stays inside its own day, which is what keeps range
// clamping ('1d' / '7d' / custom) honest at the boundaries.
std::vector<CodeInterval> buildImportedIntervals(const StatsSources& src) {
  js::OrderedMap<std::string, std::vector<const ImportedCodingDay*>> byDate;
  for (const ImportedCodingDay& day : orEmpty(src.importedCodingDays)) {
    if (!isTrackedLanguage(day.language) || day.ms <= 0) continue;
    if (auto* bucket = byDate.get(day.date)) {
      bucket->push_back(&day);
    } else {
      byDate.set(day.date, {&day});
    }
  }

  std::vector<CodeInterval> intervals;
  for (const auto& [date, languages] : byDate.entries()) {
    std::vector<std::string> parts;
    {
      std::string cur;
      for (char ch : date) {
        if (ch == '-') {
          parts.push_back(cur);
          cur.clear();
        } else {
          cur += ch;
        }
      }
      parts.push_back(cur);
    }
    Opt<int64_t> nums[3];
    for (size_t i = 0; i < 3; ++i) nums[i] = i < parts.size() ? jsNumberInt(parts[i]) : std::nullopt;
    if (!nums[0] || !nums[1] || !nums[2] || *nums[0] == 0 || *nums[1] == 0 || *nums[2] == 0) continue;
    const TimeMs midnight =
        fromLocal(static_cast<int>(*nums[0]), static_cast<int>(*nums[1] - 1), static_cast<int>(*nums[2]));
    // A day can't hold more than 24h; scale down rather than spill into the next
    // day, which would corrupt that day's totals.
    int64_t total = 0;
    for (const ImportedCodingDay* entry : languages) total += entry->ms;
    const bool scaled = total > kDayMs;
    const double scale = scaled ? static_cast<double>(kDayMs) / static_cast<double>(total) : 1.0;

    TimeMs cursor = midnight;
    for (const ImportedCodingDay* entry : languages) {
      const int64_t ms =
          scaled ? static_cast<int64_t>(std::floor(static_cast<double>(entry->ms) * scale)) : entry->ms;
      if (ms <= 0) continue;
      CodeInterval ci;
      ci.startedAt = cursor;
      ci.endedAt = cursor + ms;
      ci.language = entry->language;
      ci.projectName = std::string(kImportedProjectLabel);
      ci.filePath = "wakatime:" + date + ":" + entry->language;
      ci.fileName = entry->language;
      intervals.push_back(std::move(ci));
      cursor += ms;
    }
  }
  return intervals;
}

// Live coding intervals (recorded sessions plus whatever is being edited right
// now). Only languages in the extension map are counted.
std::vector<CodeInterval> buildLiveCodeIntervals(const StatsSources& src) {
  std::vector<CodeInterval> intervals;
  for (const CodingSession& s : orEmpty(src.codingSessions)) {
    if (!isTrackedLanguage(s.language)) continue;
    intervals.push_back({s.startedAt, s.endedAt, s.language, s.projectName, s.filePath, s.fileName});
  }
  if (src.liveCoding && isTrackedLanguage(src.liveCoding->language)) {
    const LiveCodingSession& live = *src.liveCoding;
    intervals.push_back({live.startedAt, src.now, live.language, live.projectName, live.filePath, live.fileName});
  }
  return intervals;
}

namespace {

std::string projectOrNone(const CodeInterval& i) { return i.projectName ? *i.projectName : "No project"; }

std::vector<CodeStatsEntry> sumCodeByKey(const std::vector<CodeInterval>& intervals, TimeMs rangeStart,
                                         TimeMs rangeEnd, bool byProject) {
  struct Total {
    std::string label;
    int64_t ms;
  };
  js::OrderedMap<std::string, Total> totals;
  for (const CodeInterval& interval : intervals) {
    const int64_t ms = overlapMs(interval.startedAt, interval.endedAt, rangeStart, rangeEnd);
    if (ms <= 0) continue;
    const std::string key = byProject ? projectOrNone(interval) : interval.language;
    if (Total* existing = totals.get(key)) {
      existing->ms += ms;
    } else {
      totals.set(key, Total{key, ms});
    }
  }
  std::vector<CodeStatsEntry> out;
  for (const auto& [key, v] : totals.entries()) out.push_back({key, v.label, v.ms, std::nullopt});
  stableSort(out, [](const CodeStatsEntry& a, const CodeStatsEntry& b) { return a.ms > b.ms; });
  return out;
}

std::map<std::string, std::vector<CodeStatsEntry>> sumCodeByProjectAndFile(const std::vector<CodeInterval>& intervals,
                                                                           TimeMs rangeStart, TimeMs rangeEnd) {
  struct File {
    std::string label;
    int64_t ms;
    std::string language;
  };
  js::OrderedMap<std::string, js::OrderedMap<std::string, File>> byProject;
  for (const CodeInterval& interval : intervals) {
    const int64_t ms = overlapMs(interval.startedAt, interval.endedAt, rangeStart, rangeEnd);
    if (ms <= 0) continue;
    const std::string projectKey = projectOrNone(interval);
    auto* files = byProject.get(projectKey);
    if (!files) files = &byProject.set(projectKey, {});
    if (File* existing = files->get(interval.filePath)) {
      existing->ms += ms;
    } else {
      files->set(interval.filePath, File{interval.fileName, ms, interval.language});
    }
  }
  std::map<std::string, std::vector<CodeStatsEntry>> result;
  for (const auto& [projectKey, files] : byProject.entries()) {
    std::vector<CodeStatsEntry> list;
    for (const auto& [key, v] : files.entries()) list.push_back({key, v.label, v.ms, v.language});
    stableSort(list, [](const CodeStatsEntry& a, const CodeStatsEntry& b) { return a.ms > b.ms; });
    result[projectKey] = std::move(list);
  }
  return result;
}

}  // namespace

CodeStatsResult getCodeStats(const StatsSources& src, const StatsQuery& query) {
  const Range range = resolveRange(query, src.now);

  const std::vector<CodeInterval> intervals = buildLiveCodeIntervals(src);
  const std::vector<CodeInterval> imported = buildImportedIntervals(src);
  std::vector<CodeInterval> combined = intervals;
  combined.insert(combined.end(), imported.begin(), imported.end());

  CodeStatsResult out;
  out.byLanguage = sumCodeByKey(combined, range.start, range.end, false);
  out.byProject = sumCodeByKey(combined, range.start, range.end, true);
  // File breakdown stays live-only — imported days have no file attribution, and
  // a modal listing one synthetic "file" per language would be noise.
  out.byProjectFile = sumCodeByProjectAndFile(intervals, range.start, range.end);
  for (const CodeStatsEntry& e : out.byLanguage) out.totalMs += e.ms;
  for (const CodeInterval& i : imported) out.importedMs += overlapMs(i.startedAt, i.endedAt, range.start, range.end);
  return out;
}

// ---- appDetailStats.ts / codeDetailStats.ts / timerDetailStats.ts ---------------

AppDetailResult getAppDetail(const StatsSources& src, const std::string& appName, AppDetailRange range) {
  std::vector<const AppUsageSession*> sessions;
  for (const AppUsageSession& s : orEmpty(src.appUsageSessions)) {
    if (s.appName == appName) sessions.push_back(&s);
  }
  const bool isLiveMatch = src.liveApp && src.liveApp->appName == appName;
  Opt<std::string> appPath;
  bool found = false;
  for (const AppUsageSession* s : sessions) {
    if (js::truthy(s->appPath)) {
      appPath = s->appPath;
      found = true;
      break;
    }
  }
  if (!found) appPath = isLiveMatch ? src.liveApp->appPath : std::nullopt;

  std::vector<DetailInterval> intervals;
  for (const AppUsageSession* s : sessions) intervals.push_back({s->startedAt, s->endedAt});
  if (isLiveMatch) intervals.push_back({src.liveApp->startedAt, src.now});

  AppDetailResult out;
  static_cast<TimeDetail&>(out) = buildIntervalDetail(intervals, range, src.now);
  out.appName = appName;
  out.appPath = appPath;
  out.range = range;
  return out;
}

// How one programming language's time spread out, plus which projects it went
// into. Both live sessions and imported WakaTime history count toward the
// timeline, but only live sessions carry a real project name.
LanguageDetailResult getLanguageDetail(const StatsSources& src, const std::string& language, AppDetailRange range) {
  const TimeMs now = src.now;
  const TimeMs windowStart = rangeStartMs(range, now);

  std::vector<CodeInterval> combined;
  std::vector<CodeInterval> imported;
  for (CodeInterval& i : buildLiveCodeIntervals(src)) {
    if (i.language == language) combined.push_back(std::move(i));
  }
  for (CodeInterval& i : buildImportedIntervals(src)) {
    if (i.language == language) imported.push_back(std::move(i));
  }
  combined.insert(combined.end(), imported.begin(), imported.end());

  std::vector<DetailInterval> intervals;
  for (const CodeInterval& i : combined) intervals.push_back({i.startedAt, i.endedAt});

  auto clampedMs = [&](const CodeInterval& i) {
    return std::max<int64_t>(0, std::min(i.endedAt, now) - std::max(i.startedAt, windowStart));
  };

  js::OrderedMap<std::string, int64_t> projectTotals;
  for (const CodeInterval& i : combined) {
    const int64_t ms = clampedMs(i);
    if (ms <= 0) continue;
    const std::string key = projectOrNone(i);
    const int64_t* cur = projectTotals.get(key);
    projectTotals.set(key, (cur ? *cur : 0) + ms);
  }

  LanguageDetailResult out;
  static_cast<TimeDetail&>(out) = buildIntervalDetail(intervals, range, now);
  out.language = language;
  out.range = range;
  for (const auto& [key, ms] : projectTotals.entries()) out.byProject.push_back({key, key, ms, std::nullopt});
  stableSort(out.byProject, [](const CodeStatsEntry& a, const CodeStatsEntry& b) { return a.ms > b.ms; });
  for (const CodeInterval& i : imported) out.importedMs += clampedMs(i);
  return out;
}

// How one timer's tracked time spread out over the selected range. Keyed by
// timer id rather than name so a renamed timer keeps one continuous history.
TimerDetailResult getTimerDetail(const StatsSources& src, const Id& timerId, AppDetailRange range) {
  const Timer* timer = nullptr;
  for (const Timer& t : orEmpty(src.timers)) {
    if (t.id == timerId) {
      timer = &t;
      break;
    }
  }
  std::vector<DetailInterval> intervals;
  for (const TimerSession& s : orEmpty(src.timerSessions)) {
    if (s.timerId == timerId) intervals.push_back({s.startedAt, s.endedAt});
  }
  // A running timer's current stretch isn't a session yet, but it is time the
  // user can see ticking — leaving it out would make the modal disagree with
  // the timer card next to it.
  if (timer && timer->runningSince) intervals.push_back({*timer->runningSince, src.now});

  TimerDetailResult out;
  static_cast<TimeDetail&>(out) = buildIntervalDetail(intervals, range, src.now);
  out.timerId = timerId;
  if (timer) {
    out.name = timer->name;
  } else {
    const auto names = resolveTimerNames(src);
    const auto it = names.find(timerId);
    out.name = it != names.end() ? it->second : "Deleted timer";
  }
  out.range = range;
  out.deleted = timer == nullptr;
  return out;
}

// ---- homeSummary.ts ------------------------------------------------------------

HomeSummary getHomeSummary(const StatsSources& src, const std::vector<AchievementSummary>& achievements) {
  const TimeMs now = src.now;
  const TimeMs dayStart = startOfLocalDay(now);
  HomeSummary out;

  for (const TimerSession& s : orEmpty(src.timerSessions)) out.timerMsToday += overlapMs(s.startedAt, s.endedAt, dayStart, now);
  for (const Timer& t : orEmpty(src.timers)) {
    if (t.runningSince) out.timerMsToday += overlapMs(*t.runningSince, now, dayStart, now);
  }
  for (const AppUsageSession& s : orEmpty(src.appUsageSessions)) {
    out.appMsToday += overlapMs(s.startedAt, s.endedAt, dayStart, now);
  }
  if (src.liveApp) out.appMsToday += overlapMs(src.liveApp->startedAt, now, dayStart, now);

  for (const Task& task : orEmpty(src.tasks)) {
    if (task.status == TaskStatus::Finished && task.statusChangedAt && *task.statusChangedAt >= dayStart) {
      ++out.tasksCompletedToday;
    }
  }

  std::vector<Timer> timers = orEmpty(src.timers);
  stableSort(timers, [](const Timer& a, const Timer& b) { return a.updatedAt > b.updatedAt; });
  if (timers.size() > 3) timers.resize(3);
  out.recentTimers = std::move(timers);

  std::vector<const Task*> finished;
  for (const Task& task : orEmpty(src.tasks)) {
    if (task.status == TaskStatus::Finished && task.statusChangedAt) finished.push_back(&task);
  }
  stableSort(finished, [](const Task* a, const Task* b) { return *a->statusChangedAt > *b->statusChangedAt; });
  if (!finished.empty()) {
    const Task* last = finished.front();
    const Category* category = nullptr;
    for (const Category& c : orEmpty(src.categories)) {
      if (c.id == last->categoryId) {
        category = &c;
        break;
      }
    }
    const Project* project = nullptr;
    if (category) {
      for (const Project& p : orEmpty(src.projects)) {
        if (p.id == category->projectId) {
          project = &p;
          break;
        }
      }
    }
    if (project) out.recentProject = RecentProjectLink{project->id, project->name, last->name, *last->statusChangedAt};
  }

  std::vector<const Note*> notes;
  for (const Note& n : orEmpty(src.notes)) notes.push_back(&n);
  stableSort(notes, [](const Note* a, const Note* b) { return a->updatedAt > b->updatedAt; });
  for (size_t i = 0; i < notes.size() && i < 3; ++i) {
    out.recentNotes.push_back({notes[i]->id, notes[i]->title, notes[i]->updatedAt});
  }

  std::vector<AchievementSummary> unlocked;
  std::vector<AchievementSummary> locked;
  for (const AchievementSummary& a : achievements) (a.unlockedAt ? unlocked : locked).push_back(a);
  stableSort(unlocked, [](const AchievementSummary& a, const AchievementSummary& b) { return *a.unlockedAt > *b.unlockedAt; });
  stableSort(locked, [](const AchievementSummary& a, const AchievementSummary& b) { return a.progress > b.progress; });
  if (unlocked.size() > 3) unlocked.resize(3);
  if (locked.size() > 3) locked.resize(3);
  out.recentAchievements = std::move(unlocked);
  out.closeAchievements = std::move(locked);
  return out;
}

}  // namespace shiba::core
