// Engine wiring: watcher actions reach the stores and the bus, the heartbeat
// server feeds the code tracker, sessions are stored on stop.
#include <doctest/doctest.h>
#include <httplib.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "alarm_sound.hpp"
#include "engine.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/core/time_util.hpp"

using namespace shiba;

namespace {

struct TempData {
  std::filesystem::path dir;
  std::unique_ptr<core::StoreContext> ctx;
  TempData() {
    // Alerts only log: the tests must not post notifications or play sound.
    setenv("SHIBA_ALERTS_LOG_ONLY", "1", 1);
    dir = std::filesystem::temp_directory_path() /
          ("shiba-app-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);
    ctx = std::make_unique<core::StoreContext>(dir);
    REQUIRE(ctx->open());
  }
  ~TempData() {
    ctx.reset();
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  core::Database& db() { return *ctx->db(); }
};

}  // namespace

TEST_CASE("a due alarm is marked triggered and rings once") {
  TempData data;
  const auto now = core::nowMs();
  const auto lt = core::toLocal(now);
  AlarmFormInput a;
  a.name = "Stand up";
  a.hour = lt.hour;
  a.minute = lt.minute;
  REQUIRE(core::createAlarm(data.db(), a));
  a.name = "Second";
  REQUIRE(core::createAlarm(data.db(), a));

  const auto actions = core::checkClock(core::listAlarms(data.db()), core::listCountdownTimers(data.db()), now);
  CHECK(Engine::applyActions(actions, data.db(), now));
  for (const auto& alarm : core::listAlarms(data.db())) {
    CHECK(alarm.lastTriggeredAt.has_value());
    CHECK_FALSE(alarm.enabled);  // one-time alarms disable themselves
  }
  // Same minute again: nothing fires.
  const auto again = core::checkClock(core::listAlarms(data.db()), core::listCountdownTimers(data.db()), now + 1000);
  CHECK_FALSE(Engine::applyActions(again, data.db(), now + 1000));
}

TEST_CASE("an expired countdown is finished") {
  TempData data;
  CountdownTimerFormInput in;
  in.name = "Tea";
  in.durationMs = 1000;
  auto timer = core::createCountdownTimer(data.db(), in);
  REQUIRE(timer);
  REQUIRE(core::startCountdownTimer(data.db(), timer->id));
  const auto later = core::nowMs() + 5000;
  const auto actions = core::checkClock(core::listAlarms(data.db()), core::listCountdownTimers(data.db()), later);
  CHECK(Engine::applyActions(actions, data.db(), later));
  CHECK(core::listCountdownTimers(data.db()).front().status == CountdownTimerStatus::Finished);
}

TEST_CASE("a due recurring task resets and broadcasts todo:recurring-due") {
  TempData data;
  ProjectFormInput pin;
  pin.name = "P";
  auto project = core::createProject(data.db(), pin);
  REQUIRE(project);
  CategoryFormInput cin;
  cin.name = "C";
  auto category = core::createCategory(data.db(), project->id, cin);
  REQUIRE(category);
  TaskFormInput tin;
  tin.name = "Water plants";
  tin.recurrence = Recurrence{};
  auto task = core::createTask(data.db(), category->id, std::nullopt, tin);
  REQUIRE(task);
  REQUIRE(core::setTaskStatus(data.db(), task->id, TaskStatus::Finished));
  auto finished = core::listTasks(data.db()).front();
  REQUIRE(finished.nextDueAt.has_value());

  std::string seen;
  const auto sub = core::EventBus::instance().subscribe(core::topics::kRecurringTaskDue,
                                                        [&](const nlohmann::json& p) { seen = p.value("name", ""); });
  const auto at = *finished.nextDueAt + 1;
  Engine::applyActions(core::checkRecurring(core::listTasks(data.db()), at), data.db(), at);
  core::EventBus::instance().unsubscribe(sub);
  CHECK(seen == "Water plants");
  CHECK(core::listTasks(data.db()).front().status == TaskStatus::Todo);
}

TEST_CASE("heartbeats on the bound port become a stored coding session") {
  TempData data;
  setenv("SHIBA_HEARTBEAT_PORT", "0", 1);
  Engine engine;
  engine.start(data.ctx->db());
  const int port = engine.heartbeatPort();
  REQUIRE(port > 0);
  CHECK(port != 51820);

  httplib::Client client("127.0.0.1", port);
  auto res = client.Post("/heartbeat",
                         R"({"filePath":"/tmp/x/main.cpp","fileName":"main.cpp","projectName":"x","language":"cpp"})",
                         "application/json");
  REQUIRE(res);
  CHECK(res->status == 204);
  std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  res = client.Post("/heartbeat", R"({"filePath":"/tmp/x/main.cpp","language":"cpp"})", "application/json");
  REQUIRE(res);
  CHECK(engine.liveCodingSession().has_value());
  auto ping = client.Get("/ping");
  REQUIRE(ping);
  CHECK(ping->status == 200);

  engine.stop();  // finalizes the coding session into the store
  const auto sessions = core::listCodingSessions(data.db());
  REQUIRE(sessions.size() == 1);
  CHECK(sessions[0].fileName == "main.cpp");
  CHECK(sessions[0].durationMs >= 1000);
  // The server outlives stop() (identity switch keeps the port) until shutdown().
  CHECK(engine.heartbeatPort() == port);
  engine.shutdown();
  CHECK(engine.heartbeatPort() == 0);
}

TEST_CASE("restart on another database after an identity switch") {
  TempData a, b;
  setenv("SHIBA_HEARTBEAT_PORT", "0", 1);
  Engine engine;
  engine.start(a.ctx->db());
  const int port = engine.heartbeatPort();
  engine.stop();
  engine.start(b.ctx->db());
  CHECK(engine.heartbeatPort() == port);
  httplib::Client client("127.0.0.1", port);
  REQUIRE(client.Post("/heartbeat", R"({"filePath":"/tmp/y.ts","language":"typescript"})", "application/json"));
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  REQUIRE(client.Post("/heartbeat", R"({"filePath":"/tmp/y.ts","language":"typescript"})", "application/json"));
  engine.shutdown();
  CHECK(core::listCodingSessions(a.db()).empty());
  CHECK(core::listCodingSessions(b.db()).size() == 1);
}

TEST_CASE("the alarm chime has three audible notes 450 ms apart") {
  constexpr int rate = 48000;
  const int n = ui::alarmSoundSampleCount(rate);
  CHECK(n > rate);  // > 1 s
  auto peakNear = [&](double t) {
    float peak = 0;
    for (int i = static_cast<int>(t * rate); i < static_cast<int>((t + 0.05) * rate); ++i)
      peak = std::max(peak, std::abs(ui::alarmSoundSample(i, rate)));
    return peak;
  };
  CHECK(peakNear(0.0) > 0.2f);
  CHECK(peakNear(0.45) > 0.2f);
  CHECK(peakNear(0.9) > 0.2f);
  CHECK(peakNear(0.36) < 0.05f);  // the gap between notes decays to near silence
  for (int i = 0; i < n; ++i) REQUIRE(std::abs(ui::alarmSoundSample(i, rate)) <= 1.0f);
}
