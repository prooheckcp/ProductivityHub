#include "stats_data.hpp"


#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "shiba/core/achievements.hpp"
#include "shiba/core/app_categories.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/logic/stats.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/core/stores/session_log.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/platform/memory.hpp"
#include "shiba/ui/memory_trim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/services.hpp"

namespace shiba::ui::stats {
namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

bool debugLog() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_STATS_DEBUG");
    return v != nullptr && std::string(v) == "1";
  }();
  return on;
}

// ---- Worker ------------------------------------------------------------------------------
// One detached thread for the process lifetime. Its state is leaked on purpose
// so nothing is torn down under it during static destruction at exit.

struct Worker {
  std::mutex mutex;
  std::condition_variable cv;
  std::deque<std::function<void()>> jobs;
};

Worker& worker() {
  static Worker* w = [] {
    auto* created = new Worker();
    std::thread([created] {
      for (;;) {
        std::function<void()> job;
        {
          std::unique_lock lock(created->mutex);
          created->cv.wait(lock, [&] { return !created->jobs.empty(); });
          job = std::move(created->jobs.front());
          created->jobs.pop_front();
        }
        job();
      }
    }).detach();
    return created;
  }();
  return *w;
}

// ---- Change tracking ------------------------------------------------------------------------

enum DataBits : uint32_t {
  kTimersBit = 1u << 0,    // timers + timer sessions
  kAppUsageBit = 1u << 1,  // app usage sessions
  kCodeBit = 1u << 2,      // coding sessions + imported days
  kTodoBit = 1u << 3,      // projects, categories, tasks
  kNotesBit = 1u << 4,
  kAchievementsBit = 1u << 5,
  kAllBits = 0x3f,
};

// Worker side: which cached lists must be re-read. UI side: a version per bit so
// each view knows whether its result is stale.
std::atomic<uint32_t> g_dirty{kAllBits};
std::atomic<uint64_t> g_versions[6];

void markChanged(uint32_t bits) {
  g_dirty.fetch_or(bits);
  for (int i = 0; i < 6; ++i)
    if (bits & (1u << i)) g_versions[i].fetch_add(1);
}

uint64_t versionOf(uint32_t bits) {
  uint64_t v = 0;
  for (int i = 0; i < 6; ++i)
    if (bits & (1u << i)) v += g_versions[i].load() * (static_cast<uint64_t>(i) * 1000003ull + 1);
  return v;
}

void dropSnapshot();  // below

void ensureSubscribed() {
  static bool done = false;
  if (done) return;
  done = true;
  auto& bus = core::EventBus::instance();
  bus.subscribe(core::topics::kTimersChanged, [](const nlohmann::json&) { markChanged(kTimersBit); });
  bus.subscribe(core::topics::kAppUsageChanged, [](const nlohmann::json&) { markChanged(kAppUsageBit); });
  bus.subscribe(core::topics::kCodeSessionsChanged, [](const nlohmann::json&) { markChanged(kCodeBit); });
  bus.subscribe(core::topics::kTodoChanged, [](const nlohmann::json&) { markChanged(kTodoBit); });
  bus.subscribe(core::topics::kNotesChanged, [](const nlohmann::json&) { markChanged(kNotesBit); });
  bus.subscribe(core::topics::kAchievementsChanged, [](const nlohmann::json&) { markChanged(kAchievementsBit); });
  bus.subscribe(core::topics::kAchievementsUnlocked, [](const nlohmann::json&) { markChanged(kAchievementsBit); });
  bus.subscribe(core::topics::kIdentityChanged, [](const nlohmann::json&) { markChanged(kAllBits); });
  onMemoryTrim([] { runInBackground(dropSnapshot); });
}

// ---- Worker-side snapshot of the stores --------------------------------------------------------

struct Snapshot {
  std::vector<Timer> timers;
  std::vector<TimerSession> timerSessions;
  std::vector<AppUsageSession> appUsage;
  std::vector<CodingSession> coding;
  std::vector<ImportedCodingDay> imported;
  std::vector<Project> projects;
  std::vector<Category> categories;
  std::vector<Task> tasks;
  std::vector<Note> notes;
  uint32_t loaded = 0;
  // Where each append-mostly log was last read up to (stores/session_log.hpp):
  // an app switch adds one row, so a reload reads one row, not 75k.
  core::SessionLogCursor timerSessionsCursor, appUsageCursor, codingCursor, importedCursor;
  // getAppCategory's cache (appCategory.ts), keyed by appCategoryCacheKey.
  std::unordered_map<std::string, Opt<std::string>> categoryCache;
  // appUsage[0, categoryScanned) are all in categoryCache.
  size_t categoryScanned = 0;
};

Snapshot& snapshot() {
  static Snapshot* s = new Snapshot();
  return *s;
}

// Window out of sight: the session logs (tens of MB) go, the category cache
// (one mdls process per app to rebuild) stays.
void dropSnapshot() {
  Snapshot& s = snapshot();
  if (s.loaded == 0) return;
  Snapshot empty;
  empty.categoryCache = std::move(s.categoryCache);
  s = std::move(empty);
  platform::releaseFreeMemory();
}

// Folds an incremental read into `dst`. True when it was a full read.
template <class T>
bool applyLogRead(std::vector<T>& dst, core::SessionLogRead<T>&& read) {
  if (read.full) {
    dst = std::move(read.rows);
    dst.shrink_to_fit();
    return true;
  }
  dst.insert(dst.end(), std::make_move_iterator(read.rows.begin()), std::make_move_iterator(read.rows.end()));
  return false;
}

// Re-reads the lists in `needed` that changed or were never read. The session
// logs only read what was appended since the last read. Worker thread.
// Returns true when a large log was read in full (worth giving memory back after).
bool ensureLoaded(Snapshot& s, uint32_t needed) {
  const uint32_t stale = (g_dirty.fetch_and(~needed) & needed) | (needed & ~s.loaded);
  if (stale == 0) return false;
  auto db = app().db();
  if (!db) {
    s = Snapshot{};
    return false;
  }
  const auto t0 = Clock::now();
  bool bigRead = false;
  size_t appRows = 0;
  if (stale & kTimersBit) {
    s.timers = core::listTimers(*db);
    applyLogRead(s.timerSessions, core::readTimerSessionsSince(*db, s.timerSessionsCursor));
  }
  if (stale & kAppUsageBit) {
    auto read = core::readAppUsageSessionsSince(*db, s.appUsageCursor);
    appRows = read.rows.size();
    // Stats never look at a session's id: dropping it saves ~50 bytes a row.
    for (AppUsageSession& row : read.rows) std::string().swap(row.id);
    if (applyLogRead(s.appUsage, std::move(read))) {
      s.categoryScanned = 0;
      bigRead = appRows > 1000;
    }
  }
  if (stale & kCodeBit) {
    applyLogRead(s.coding, core::readCodingSessionsSince(*db, s.codingCursor));
    applyLogRead(s.imported, core::readImportedCodingDaysSince(*db, s.importedCursor));
  }
  if (stale & kTodoBit) {
    s.projects = core::listProjects(*db);
    s.categories = core::listCategories(*db);
    s.tasks = core::listTasks(*db);
  }
  if (stale & kNotesBit) s.notes = core::listNotes(*db);
  s.loaded |= stale;
  if (debugLog())
    std::fprintf(stderr, "[stats] loaded bits 0x%x in %.1f ms (%zu app sessions, %zu read; %zu coding sessions)\n", stale,
                 msSince(t0), s.appUsage.size(), appRows, s.coding.size());
  return bigRead;
}

struct LiveSessions {
  Opt<core::LiveAppUsage> app;
  Opt<core::LiveCodingSession> coding;
};

// Read on the UI thread when a job is scheduled: the trackers belong to the app.
LiveSessions captureLive() {
  LiveSessions live;
  const Services& svc = services();
  if (svc.liveAppUsage) live.app = svc.liveAppUsage();
  if (svc.liveCodingSession) live.coding = svc.liveCodingSession();
  return live;
}

core::StatsSources sourcesFrom(const Snapshot& s, const LiveSessions& live, TimeMs now) {
  core::StatsSources src;
  src.now = now;
  src.timers = &s.timers;
  src.timerSessions = &s.timerSessions;
  src.appUsageSessions = &s.appUsage;
  src.codingSessions = &s.coding;
  src.importedCodingDays = &s.imported;
  src.projects = &s.projects;
  src.categories = &s.categories;
  src.tasks = &s.tasks;
  src.notes = &s.notes;
  src.liveApp = live.app;
  src.liveCoding = live.coding;
  return src;
}

// ---- App categories (main/appCategory.ts) --------------------------------------------------------

// CATEGORY_AUTO_DETECT_SUPPORTED: Spotlight metadata via mdls exists on macOS only.
bool categoryAutoDetectSupported() {
  static const bool supported = std::filesystem::exists("/usr/bin/mdls");
  return supported;
}

// `mdls -raw -name kMDItemAppStoreCategory <path>`, trimmed; nullopt when the command failed.
Opt<std::string> mdlsOutput(const std::string& appPath) {
  std::string quoted = "'";
  for (char c : appPath) {
    if (c == '\'')
      quoted += "'\\''";
    else
      quoted += c;
  }
  quoted += "'";
  const std::string cmd = "/usr/bin/mdls -raw -name kMDItemAppStoreCategory " + quoted + " 2>/dev/null";
  FILE* pipe = popen(cmd.c_str(), "r");
  if (pipe == nullptr) return std::nullopt;
  std::string out;
  char buf[256];
  while (size_t n = std::fread(buf, 1, sizeof buf, pipe)) out.append(buf, n);
  const int status = pclose(pipe);
  if (status != 0) return std::nullopt;
  const auto first = out.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return std::string();
  const auto last = out.find_last_not_of(" \t\r\n");
  return out.substr(first, last - first + 1);
}

Opt<std::string> explicitLookup(const std::string& name) { return core::lookupExplicitCategory(name); }
Opt<std::string> knownLookup(const std::string& name) { return core::lookupKnownCategory(name); }

Opt<std::string> resolveCategory(const std::string& appName, const Opt<std::string>& appPath, bool allowMdls) {
  return core::resolveAppCategory(appName, appPath, allowMdls && categoryAutoDetectSupported(), explicitLookup,
                                  mdlsOutput, knownLookup);
}

struct AppKey {
  std::string name;
  Opt<std::string> path;
};

// Every (app, path) pair the stats can show, not yet in the category cache.
// Only sessions after s.categoryScanned can hold new pairs.
std::vector<AppKey> unresolvedApps(const Snapshot& s, const LiveSessions& live) {
  std::set<std::string> seen;
  std::vector<AppKey> out;
  auto consider = [&](const std::string& name, const Opt<std::string>& path) {
    const std::string key = core::appCategoryCacheKey(name, path);
    if (s.categoryCache.count(key) || !seen.insert(key).second) return;
    out.push_back({name, path});
  };
  for (size_t i = s.categoryScanned; i < s.appUsage.size(); ++i) consider(s.appUsage[i].appName, s.appUsage[i].appPath);
  if (live.app) consider(live.app->appName, live.app->appPath);
  return out;
}

// getAppCategory for every unresolved app at once, the way the TS awaited them
// with Promise.all: mdls takes ~250 ms per call, so they run side by side.
void resolveCategoriesInParallel(Snapshot& s, const std::vector<AppKey>& apps) {
  if (apps.empty()) return;
  std::vector<Opt<std::string>> results(apps.size());
  std::atomic<size_t> next{0};
  const size_t threads = std::min<size_t>(16, apps.size());
  std::vector<std::thread> pool;
  for (size_t i = 0; i < threads; ++i) {
    pool.emplace_back([&] {
      for (size_t k; (k = next.fetch_add(1)) < apps.size();) results[k] = resolveCategory(apps[k].name, apps[k].path, true);
    });
  }
  for (auto& t : pool) t.join();
  for (size_t i = 0; i < apps.size(); ++i) s.categoryCache[core::appCategoryCacheKey(apps[i].name, apps[i].path)] = results[i];
}

// ---- UI-side request bookkeeping ------------------------------------------------------------

// One cached async result: the newest value, what it was computed for, and
// whether a job is out.
template <typename T>
struct Slot {
  std::unique_ptr<T> value;
  std::string valueKey;       // request key + data version of `value`
  std::string inFlightKey;    // non-empty while a job runs
  bool inFlight = false;
  std::string startedRequest;  // request part of the newest job's key
  Clock::time_point startedAt;  // when that job was scheduled
};

// A refresh for the same request after a store published (an app switch adds a
// session every few seconds, engine flushes come in bursts) starts at most once
// per kRefreshGap; a frame is booked for when it may. A different request
// (another range, app, timer) starts at once. Between refreshes the shown
// result keeps the live session it was computed with.
constexpr auto kRefreshGap = std::chrono::milliseconds(2000);

template <typename T>
bool throttled(Slot<T>& slot, const std::string& requestKey) {
  if (syncMode() || !slot.value || slot.startedRequest != requestKey) return false;
  const auto due = slot.startedAt + kRefreshGap;
  const auto now = Clock::now();
  if (now >= due) return false;
  requestRedrawIn(static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(due - now).count()) + 1);
  return true;
}

template <typename T>
void markStarted(Slot<T>& slot, const std::string& requestKey, const std::string& key) {
  slot.inFlight = true;
  slot.inFlightKey = key;
  slot.startedRequest = requestKey;
  slot.startedAt = Clock::now();
}

std::string queryKey(const StatsQuery& q) {
  std::string k = std::to_string(static_cast<int>(q.range));
  if (q.startMs) k += ":" + std::to_string(*q.startMs);
  k += "-";
  if (q.endMs) k += std::to_string(*q.endMs);
  k += "|";
  if (q.category) k += *q.category;
  return k;
}

// Schedules `compute` (worker) when `slot` is not current for `key`, then
// returns the newest value. `compute` returns the value to store.
template <typename T>
const T* request(Slot<T>& slot, const std::string& requestKey, const std::string& key, std::function<T()> compute) {
  ensureSubscribed();
  if (slot.valueKey != key && !slot.inFlight && !throttled(slot, requestKey)) {
    markStarted(slot, requestKey, key);
    runInBackground([&slot, key, compute = std::move(compute)] {
      auto result = std::make_shared<T>(compute());
      core::MainQueue::instance().post([&slot, key, result] {
        slot.value = std::make_unique<T>(std::move(*result));
        slot.valueKey = key;
        slot.inFlight = false;
        requestRedraw();
      });
    });
  }
  return slot.value.get();
}

}  // namespace

bool syncMode() {
  static const bool sync = std::getenv("SHIBA_SCREENSHOT") != nullptr && *std::getenv("SHIBA_SCREENSHOT") != '\0';
  return sync;
}

void runInBackground(std::function<void()> job) {
  if (syncMode()) {
    job();
    return;
  }
  Worker& w = worker();
  {
    std::lock_guard lock(w.mutex);
    w.jobs.push_back(std::move(job));
  }
  w.cv.notify_one();
}

const StatsBundle* statsFor(const StatsQuery& query) {
  static Slot<StatsBundle> slot;
  constexpr uint32_t bits = kTimersBit | kAppUsageBit | kCodeBit | kTodoBit;
  const std::string requestKey = queryKey(query);
  const std::string key = requestKey + "#" + std::to_string(versionOf(bits));
  if (slot.valueKey == key || slot.inFlight) return slot.value.get();
  ensureSubscribed();
  if (throttled(slot, requestKey)) return slot.value.get();

  // Not request(): the category pass may post twice (fast provisional result,
  // then the one with Spotlight categories).
  markStarted(slot, requestKey, key);
  const LiveSessions live = captureLive();
  const TimeMs now = core::nowMs();
  runInBackground([key, query, live, now] {
    Snapshot& s = snapshot();
    const bool bigRead = ensureLoaded(s, bits);
    const core::StatsSources src = sourcesFrom(s, live, now);
    const bool support = categoryAutoDetectSupported();

    auto compute = [&](const core::AppCategoryResolver& categoryOf) {
      auto bundle = std::make_shared<StatsBundle>();
      const auto t0 = Clock::now();
      bundle->stats = core::getStats(src, query, categoryOf, support);
      const double statsMs = msSince(t0);
      const auto t1 = Clock::now();
      bundle->todo = core::getTodoStats(src, query);
      bundle->code = core::getCodeStats(src, query);
      if (debugLog())
        std::fprintf(stderr, "[stats] getStats %.1f ms, getTodoStats+getCodeStats %.1f ms (%zu app sessions)\n", statsMs,
                     msSince(t1), s.appUsage.size());
      return bundle;
    };
    auto post = [&](std::shared_ptr<StatsBundle> bundle, bool final) {
      core::MainQueue::instance().post([bundle, key, final] {
        slot.value = std::make_unique<StatsBundle>(std::move(*bundle));
        if (final) {
          slot.valueKey = key;
          slot.inFlight = false;
        }
        requestRedraw();
      });
    };
    auto cached = [&s](const std::string& name, const Opt<std::string>& path) -> Opt<std::string> {
      const auto it = s.categoryCache.find(core::appCategoryCacheKey(name, path));
      if (it != s.categoryCache.end()) return it->second;
      return resolveCategory(name, path, false);
    };

    const std::vector<AppKey> missing = unresolvedApps(s, live);
    const size_t scanned = s.appUsage.size();
    if (!missing.empty() && support && !syncMode()) {
      // Show the curated-map categories now; Spotlight answers follow.
      post(compute(cached), false);
    }
    const auto t0 = Clock::now();
    resolveCategoriesInParallel(s, missing);
    s.categoryScanned = scanned;
    if (debugLog() && !missing.empty())
      std::fprintf(stderr, "[stats] resolved %zu app categories in %.1f ms\n", missing.size(), msSince(t0));
    post(compute(cached), true);
    if (bigRead) platform::releaseFreeMemory();
  });
  return slot.value.get();
}

const AppDetailResult* appDetail(const std::string& appName, AppDetailRange range) {
  static Slot<AppDetailResult> slot;
  const std::string requestKey = appName + "|" + std::to_string(static_cast<int>(range));
  const std::string key = requestKey + "#" + std::to_string(versionOf(kAppUsageBit));
  const LiveSessions live = slot.valueKey == key || slot.inFlight ? LiveSessions{} : captureLive();
  const TimeMs now = core::nowMs();
  return request<AppDetailResult>(slot, requestKey, key, [appName, range, live, now] {
    Snapshot& s = snapshot();
    const bool bigRead = ensureLoaded(s, kAppUsageBit);
    AppDetailResult out = core::getAppDetail(sourcesFrom(s, live, now), appName, range);
    if (bigRead) platform::releaseFreeMemory();
    return out;
  });
}

const TimerDetailResult* timerDetail(const std::string& timerId, AppDetailRange range) {
  static Slot<TimerDetailResult> slot;
  const std::string requestKey = timerId + "|" + std::to_string(static_cast<int>(range));
  const std::string key = requestKey + "#" + std::to_string(versionOf(kTimersBit));
  const TimeMs now = core::nowMs();
  return request<TimerDetailResult>(slot, requestKey, key, [timerId, range, now] {
    Snapshot& s = snapshot();
    ensureLoaded(s, kTimersBit);
    return core::getTimerDetail(sourcesFrom(s, LiveSessions{}, now), timerId, range);
  });
}

const LanguageDetailResult* languageDetail(const std::string& language, AppDetailRange range) {
  static Slot<LanguageDetailResult> slot;
  const std::string requestKey = language + "|" + std::to_string(static_cast<int>(range));
  const std::string key = requestKey + "#" + std::to_string(versionOf(kCodeBit));
  const LiveSessions live = slot.valueKey == key || slot.inFlight ? LiveSessions{} : captureLive();
  const TimeMs now = core::nowMs();
  return request<LanguageDetailResult>(slot, requestKey, key, [language, range, live, now] {
    Snapshot& s = snapshot();
    ensureLoaded(s, kCodeBit);
    return core::getLanguageDetail(sourcesFrom(s, live, now), language, range);
  });
}

const HomeSummary* homeSummary() {
  static Slot<HomeSummary> slot;
  // Home polled every 30 s: fold the half-minute into the key so it refreshes
  // even when nothing published (the "today" totals move with the clock).
  const TimeMs now = core::nowMs();
  const uint32_t bits = kTimersBit | kAppUsageBit | kTodoBit | kNotesBit | kAchievementsBit;
  const std::string key = std::to_string(now / 30000) + "#" + std::to_string(versionOf(bits));
  const LiveSessions live = slot.valueKey == key || slot.inFlight ? LiveSessions{} : captureLive();
  const HomeSummary* out = request<HomeSummary>(slot, "home", key, [live, now] {
    Snapshot& s = snapshot();
    // Today's app sessions come from the indexed range query; the full log is
    // only read by Stats.
    ensureLoaded(s, kTimersBit | kTodoBit | kNotesBit);
    g_dirty.fetch_and(~static_cast<uint32_t>(kAchievementsBit));
    auto db = app().db();
    std::vector<AppUsageSession> today;
    AchievementProgress progress;
    if (db) {
      today = core::listAppUsageSessionsInRange(*db, core::startOfLocalDay(now), now + 1);
      progress = core::getAchievementProgress(*db);
    }
    core::StatsSources src = sourcesFrom(s, live, now);
    src.appUsageSessions = &today;
    const auto t0 = Clock::now();
    HomeSummary summary = core::getHomeSummary(src, core::describeAchievements(progress));
    if (debugLog()) std::fprintf(stderr, "[stats] getHomeSummary %.1f ms\n", msSince(t0));
    return summary;
  });
  return out;
}

// ---- SHIBA_PERF_SIM: reproducible app-switching load (development only) ----------------------
// SHIBA_PERF_SIM=home|stats appends a fake app session every SHIBA_PERF_SIM_MS
// (default 3000) to the open database, the way the engine does on a real app
// switch, and pulls homeSummary() / statsFor(7d) on the UI thread right after
// each append and once a second (Home's live clock redraws every second). The
// pulls stand in for the frames a visible window would draw, so the data path
// can be measured with the window hidden (--hidden). Ignored unless
// SHIBA_USER_DATA_DIR points at a scratch copy.
namespace {
struct PerfSim {
  PerfSim() {
    const char* mode = std::getenv("SHIBA_PERF_SIM");
    const char* dir = std::getenv("SHIBA_USER_DATA_DIR");
    if (mode == nullptr || *mode == '\0' || dir == nullptr || *dir == '\0') return;
    const std::string which = mode;
    const char* msEnv = std::getenv("SHIBA_PERF_SIM_MS");
    const int intervalMs = msEnv != nullptr && std::atoi(msEnv) > 0 ? std::atoi(msEnv) : 3000;
    std::thread([which, intervalMs] {
      std::this_thread::sleep_for(std::chrono::seconds(2));
      auto pull = [which] {
        core::MainQueue::instance().post([which] {
          if (which == "stats") statsFor(StatsQuery{});
          else homeSummary();
        });
      };
      static const char* kApps[] = {"Safari", "Code", "Slack", "Terminal", "Finder", "Discord"};
      TimeMs last = core::nowMs();
      int64_t n = 0, nextAppend = intervalMs;
      for (int64_t t = 0;; t += 1000) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        if (t + 1000 >= nextAppend) {
          nextAppend += intervalMs;
          if (auto db = app().db()) {
            AppUsageSession s;
            s.id = core::newId();
            s.appName = kApps[n++ % 6];
            s.appPath = "/Applications/" + s.appName + ".app";
            s.startedAt = last;
            s.endedAt = last = core::nowMs();
            s.durationMs = s.endedAt - s.startedAt;
            core::appendAppUsageSession(*db, s);
          }
        }
        pull();
      }
    }).detach();
  }
};
const PerfSim g_perfSim;
}  // namespace

Opt<TimeMs> codeLastHeartbeatAt() {
  // Services exposes the live coding session but not the tracker's
  // lastHeartbeatAt; a live session means a heartbeat arrived within the idle
  // timeout (5 min, the same as CODE_TRACKER_CONNECTED_WINDOW_MS).
  const Services& svc = services();
  if (svc.liveCodingSession && svc.liveCodingSession()) return core::nowMs();
  return std::nullopt;
}

}  // namespace shiba::ui::stats
