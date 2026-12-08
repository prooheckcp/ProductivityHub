#include "engine.hpp"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <string>

#include "alarm_sound.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/heartbeat_server.hpp"
#include "shiba/platform/notifications.hpp"

using namespace shiba;

namespace {

bool alertsLogOnly() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_ALERTS_LOG_ONLY");
    return v != nullptr && std::string(v) == "1";
  }();
  return on;
}

int heartbeatPortFromEnv() {
  if (const char* v = std::getenv("SHIBA_HEARTBEAT_PORT"); v != nullptr && *v != '\0') {
    char* end = nullptr;
    const long p = std::strtol(v, &end, 10);
    if (end != v && *end == '\0' && p >= 0 && p <= 65535) return static_cast<int>(p);
    SDL_Log("[engine] ignoring SHIBA_HEARTBEAT_PORT=%s", v);
  }
  return net::kDefaultCodeTrackerPort;
}

std::optional<core::ActiveApp> toActive(const std::optional<platform::ForegroundApp>& app) {
  if (!app || app->name.empty()) return std::nullopt;
  core::ActiveApp a;
  a.name = core::normalizeActiveAppName(app->name);
  if (!app->path.empty()) a.path = app->path;
  return a;
}

}  // namespace

void engineNotify(const std::string& title, const std::string& body) {
  if (alertsLogOnly()) {
    SDL_Log("[engine] notification: %s | %s", title.c_str(), body.c_str());
    return;
  }
  platform::notify(title, body);
}

void engineRing() {
  if (alertsLogOnly()) {
    SDL_Log("[engine] ring");
    return;
  }
  ui::playAlarmSound();
}

Engine::Engine() = default;

Engine::~Engine() { shutdown(); }

void Engine::start(std::shared_ptr<core::Database> db) {
  if (!db) return;
  stop();
  {
    std::lock_guard lock(mutex_);
    db_ = db;
    appTracker_ = std::make_unique<core::AppTracker>([this](const AppUsageSession& s) { pendingApps_.push_back(s); });
    codeTracker_ = std::make_unique<core::CodeTracker>([this](const CodingSession& s) { pendingCodes_.push_back(s); });
    running_ = true;
  }

  if (!serverTried_) {
    serverTried_ = true;
    net::HeartbeatHandlers handlers;
    handlers.onHeartbeat = [this](const net::Heartbeat& hb) {
      core::HeartbeatPayload p{hb.filePath, hb.fileName, hb.projectName, hb.language};
      std::vector<CodingSession> codes;
      {
        std::lock_guard lock(mutex_);
        if (!codeTracker_) return;  // between identities
        codeTracker_->onHeartbeat(p, core::nowMs());
        codes.swap(pendingCodes_);
      }
      flush({}, std::move(codes));
    };
    handlers.last24hMs = [this]() -> int64_t {
      std::shared_ptr<core::Database> db;
      {
        std::lock_guard lock(mutex_);
        db = db_;
      }
      if (!db) return 0;
      const int64_t now = core::nowMs();
      const auto stored = core::listCodingSessionsInRange(*db, now - core::kLast24hMs, now);
      std::lock_guard lock(mutex_);
      return codeTracker_ ? codeTracker_->last24hCodingMs(stored, now) : 0;
    };
    auto server = std::make_unique<net::HeartbeatServer>(std::move(handlers));
    const int want = heartbeatPortFromEnv();
    if (server->start(want)) {
      std::lock_guard lock(mutex_);
      port_ = server->port();
      server_ = std::move(server);
      SDL_Log("[engine] heartbeat server listening on 127.0.0.1:%d", port_);
    } else {
      // codeTracker.ts: 'EADDRINUSE' is logged and the app carries on without it.
      SDL_Log("[engine] heartbeat server could not bind port %d; coding time will not be tracked", want);
    }
  }

  dirty_->clock = dirty_->todo = dirty_->timers = dirty_->calendar = true;
  auto& bus = core::EventBus::instance();
  auto mark = [d = dirty_](std::atomic<bool> Dirty::*flag) {
    return [d, flag](const nlohmann::json&) { ((*d).*flag) = true; };
  };
  subscriptions_ = {bus.subscribe(core::topics::kClockChanged, mark(&Dirty::clock)),
                    bus.subscribe(core::topics::kTodoChanged, mark(&Dirty::todo)),
                    bus.subscribe(core::topics::kTimersChanged, mark(&Dirty::timers)),
                    bus.subscribe(core::topics::kCalendarChanged, mark(&Dirty::calendar)),
                    bus.subscribe(core::topics::kIdentityChanged, [d = dirty_](const nlohmann::json&) {
                      d->clock = d->todo = d->timers = d->calendar = true;
                    })};
  thread_ = std::thread([this] { run(); });

  // appTracker.ts startAppTracker(): the watcher reports the current app right
  // away, then on every change.
  const bool watching = foreground_.start([this](const std::optional<platform::ForegroundApp>& app) {
    std::vector<AppUsageSession> apps;
    {
      std::lock_guard lock(mutex_);
      if (!appTracker_) return;
      appTracker_->onForegroundChanged(toActive(app), core::nowMs());
      apps.swap(pendingApps_);
    }
    flush(std::move(apps), {});
  });
  if (!watching) SDL_Log("[engine] foreground-app detection is not available here; app usage is not tracked");
}

void Engine::stop() {
  foreground_.stop();
  {
    std::lock_guard lock(mutex_);
    if (!running_) return;
    running_ = false;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
  for (auto id : subscriptions_) core::EventBus::instance().unsubscribe(id);
  subscriptions_.clear();
  std::vector<AppUsageSession> apps;
  std::vector<CodingSession> codes;
  {
    std::lock_guard lock(mutex_);
    const int64_t now = core::nowMs();
    // before-quit: stopAppTracker() / stopCodeTracker() close the open sessions.
    if (appTracker_) appTracker_->stop(now);
    if (codeTracker_) codeTracker_->stop(now);
    apps.swap(pendingApps_);
    codes.swap(pendingCodes_);
  }
  flush(std::move(apps), std::move(codes));
  std::lock_guard lock(mutex_);
  appTracker_.reset();
  codeTracker_.reset();
  db_.reset();
}

void Engine::shutdown() {
  stop();
  std::unique_ptr<net::HeartbeatServer> server;
  {
    std::lock_guard lock(mutex_);
    server.swap(server_);
    port_ = 0;
  }
  if (server) server->stop();
}

int Engine::heartbeatPort() const {
  std::lock_guard lock(mutex_);
  return port_;
}

std::optional<core::LiveAppUsage> Engine::liveAppUsage() const {
  std::lock_guard lock(mutex_);
  return appTracker_ ? appTracker_->currentAppUsage() : std::nullopt;
}

std::optional<core::LiveCodingSession> Engine::liveCodingSession() const {
  std::lock_guard lock(mutex_);
  return codeTracker_ ? codeTracker_->currentCodingSession() : std::nullopt;
}

CodeTrackerStatus Engine::codeTrackerStatus() const {
  std::lock_guard lock(mutex_);
  if (!codeTracker_) {
    CodeTrackerStatus s;
    s.port = port_;
    return s;
  }
  return codeTracker_->status(port_);
}

void Engine::resetCodeTracker() {
  std::lock_guard lock(mutex_);
  if (codeTracker_) codeTracker_->reset();
}

void Engine::flush(std::vector<AppUsageSession> apps, std::vector<CodingSession> codes) {
  if (apps.empty() && codes.empty()) return;
  std::shared_ptr<core::Database> db;
  {
    std::lock_guard lock(mutex_);
    db = db_;
  }
  if (!db) return;
  for (const auto& s : apps)
    if (!core::appendAppUsageSession(*db, s)) SDL_Log("[engine] could not store app session %s", s.appName.c_str());
  for (const auto& s : codes)
    if (!core::appendCodingSession(*db, s)) SDL_Log("[engine] could not store coding session %s", s.fileName.c_str());
}

bool Engine::applyActions(const std::vector<core::WatcherAction>& actions, core::Database& db, int64_t now) {
  using Kind = core::WatcherAction::Kind;
  bool ring = false;
  bool countdownsFinalized = false;
  for (const auto& a : actions) {
    switch (a.kind) {
      case Kind::Notify:
        engineNotify(a.title, a.body);
        break;
      case Kind::RingAlert:
        ring = true;
        break;
      case Kind::MarkAlarmTriggered:
        core::markAlarmTriggered(db, a.id);
        break;
      case Kind::FinishCountdownTimer:
        // The store finalizes every expired timer in one transaction.
        if (!countdownsFinalized) core::finalizeExpiredCountdownTimers(db, now);
        countdownsFinalized = true;
        break;
      case Kind::MarkTaskDeadlineNotified:
        core::markTaskDeadlineNotified(db, a.id);
        break;
      case Kind::ResetRecurringTask:
        core::resetRecurringTask(db, a.id);
        break;
      case Kind::BroadcastRecurringDue:
        core::EventBus::instance().publish(core::topics::kRecurringTaskDue, {{"id", a.id}, {"name", a.title}});
        break;
      case Kind::CheckTimerLinkedTasks:
        core::checkTimerLinkedTasks(db, a.id, a.value);
        break;
      case Kind::MarkReminderFired:
        core::markReminderFired(db, a.id, a.value, a.minutes);
        break;
      case Kind::BroadcastCalendarReminder:
        if (a.reminder) core::EventBus::instance().publish(core::topics::kCalendarReminder, nlohmann::json(*a.reminder));
        break;
    }
  }
  // Several alarms in the same tick ring once (the sound already repeats 3x).
  if (ring) engineRing();
  return ring;
}

void Engine::run() {
  using namespace std::chrono;
  struct Job {
    int64_t intervalMs;
    int64_t next;
  };
  const int64_t t0 = core::nowMs();
  // index.ts start order: app tracker, deadlines, timer tasks, recurring, clock,
  // calendar, code tracker. Each watcher runs once right away, as in the TS.
  Job appTick{core::kAppTrackerPollIntervalMs, t0 + core::kAppTrackerPollIntervalMs};
  Job deadlines{core::kDeadlineCheckIntervalMs, t0};
  Job timerTasks{core::kTimerTaskCheckIntervalMs, t0};
  Job recurring{core::kRecurringCheckIntervalMs, t0};
  Job clock{core::kClockCheckIntervalMs, t0};
  Job calendar{core::kCalendarCheckIntervalMs, t0};
  Job codeSweep{core::kCodeSweepIntervalMs, t0 + core::kCodeSweepIntervalMs};
  Job* jobs[] = {&appTick, &deadlines, &timerTasks, &recurring, &clock, &calendar, &codeSweep};

  std::shared_ptr<core::Database> db;
  {
    std::lock_guard lock(mutex_);
    db = db_;
  }
  std::vector<Alarm> alarms;
  std::vector<CountdownTimer> countdowns;
  std::vector<Task> tasks;
  std::vector<Timer> timers;
  std::vector<CalendarEvent> events;
  std::vector<CalendarCollection> calendars;
  auto fresh = [](std::atomic<bool>& flag) { return flag.exchange(false); };
  for (;;) {
    int64_t next = jobs[0]->next;
    for (Job* j : jobs) next = std::min(next, j->next);
    {
      std::unique_lock lock(mutex_);
      const int64_t wait = next - core::nowMs();
      if (wait > 0) cv_.wait_for(lock, milliseconds(wait), [this] { return !running_; });
      if (!running_) return;
    }
    const int64_t now = core::nowMs();
    auto due = [now](Job& j) {
      if (now < j.next) return false;
      j.next += j.intervalMs;
      if (j.next <= now) j.next = now + j.intervalMs;  // slept (laptop lid): don't replay missed ticks
      return true;
    };

    const bool tickDue = due(appTick);
    const bool sweepDue = due(codeSweep);
    if (tickDue || sweepDue) {
      std::vector<AppUsageSession> apps;
      std::vector<CodingSession> codes;
      {
        std::lock_guard lock(mutex_);
        if (tickDue && appTracker_) appTracker_->onTick(now);
        if (sweepDue && codeTracker_) codeTracker_->onSweep(now);
        apps.swap(pendingApps_);
        codes.swap(pendingCodes_);
      }
      flush(std::move(apps), std::move(codes));
    }

    // Each reload clears its flag before reading, so a change published while
    // reading (including by the actions below) is picked up on the next tick.
    if (due(clock)) {
      if (fresh(dirty_->clock)) {
        alarms = core::listAlarms(*db);
        countdowns = core::listCountdownTimers(*db);
      }
      applyActions(core::checkClock(alarms, countdowns, now), *db, now);
    }
    const bool deadlineDue = due(deadlines);
    const bool recurringDue = due(recurring);
    if (deadlineDue || recurringDue) {
      if (fresh(dirty_->todo)) tasks = core::listTasks(*db);
      if (deadlineDue) applyActions(core::checkDeadlines(tasks, now), *db, now);
      // Re-read: the deadline pass may have just written deadlineNotifiedAt.
      if (recurringDue && fresh(dirty_->todo)) tasks = core::listTasks(*db);
      if (recurringDue) applyActions(core::checkRecurring(tasks, now), *db, now);
    }
    if (due(timerTasks)) {
      if (fresh(dirty_->timers)) timers = core::listTimers(*db);
      applyActions(core::checkRunningTimers(timers, now), *db, now);
    }
    if (due(calendar)) {
      if (fresh(dirty_->calendar)) {
        events = core::listEvents(*db);
        calendars = core::listCalendars(*db);
      }
      applyActions(core::checkReminders(events, calendars, now), *db, now);
    }
  }
}

void installAchievementNotifications() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  core::EventBus::instance().subscribe(core::topics::kAchievementsUnlocked, [](const nlohmann::json& payload) {
    if (!payload.is_array()) return;
    for (const auto& v : payload) {
      if (!v.is_string()) continue;
      const std::string id = v.get<std::string>();
      for (const auto& def : core::achievementDefs())
        if (def.id == id) engineNotify("Achievement unlocked", def.title);
    }
  });
}
