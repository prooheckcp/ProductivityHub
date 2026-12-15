// Data behind the Stats, Home and detail views. The TypeScript asked the main
// process over IPC (window.api.stats.*, window.api.home.getSummary); here the
// store data is read and aggregated on one background worker so the UI thread
// never walks the full app-usage log (75k sessions on the owner's machine).
//
// Every accessor is UI-thread only. It returns the newest result it has (the
// previous one while a fresh one is computing, like the TS kept showing old
// stats during a refetch) and schedules a recompute when the query changed or
// a store published a change. Results arrive through core::MainQueue.
//
// Cost control (the owner's log grows by a row on every app switch):
//  - the worker keeps its copy of the session logs and reads only the rows
//    appended since its last read (core/stores/session_log.hpp); a restore,
//    edit, delete or identity switch makes that read a full one;
//  - a refresh caused only by a store change (same request) starts at most
//    once per 2 s; a changed request starts at once;
//  - Home reads today's app sessions with the indexed range query, never the
//    whole log.
//
// SHIBA_SCREENSHOT runs the work inline so the off-screen frames see it.
// SHIBA_STATS_DEBUG=1 logs load and aggregation timings.
// SHIBA_PERF_SIM=home|stats (scratch data only) simulates app switching for
// benchmarks; see stats_data.cpp.
#pragma once

#include <functional>
#include <string>

#include "shiba/core/models.hpp"

namespace shiba::ui::stats {

// True when work runs inline (screenshot mode).
bool syncMode();
// Runs `job` on the shared stats worker thread (inline in sync mode).
void runInBackground(std::function<void()> job);

struct StatsBundle {
  StatsResult stats;
  TodoStatsResult todo;
  CodeStatsResult code;
};

// window.api.stats.get / getTodo / getCode for one query. Null before the first result.
const StatsBundle* statsFor(const StatsQuery& query);

// window.api.stats.getAppDetail / getTimerDetail / getLanguageDetail.
const AppDetailResult* appDetail(const std::string& appName, AppDetailRange range);
const TimerDetailResult* timerDetail(const std::string& timerId, AppDetailRange range);
const LanguageDetailResult* languageDetail(const std::string& language, AppDetailRange range);

// window.api.home.getSummary (Home polled it every 30 s; this also refreshes on
// store changes).
const HomeSummary* homeSummary();

// window.api.code.getStatus().lastHeartbeatAt, as far as the UI can see it.
Opt<TimeMs> codeLastHeartbeatAt();

}  // namespace shiba::ui::stats
