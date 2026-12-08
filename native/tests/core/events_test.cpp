#include <doctest/doctest.h>

#include <thread>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"

using namespace shiba::core;

TEST_CASE("EventBus delivers to subscribers and calls the wake hook") {
  auto& bus = EventBus::instance();
  int got = 0, wakes = 0;
  bus.setWakeHook([&] { ++wakes; });
  auto id = bus.subscribe("test:topic", [&](const nlohmann::json& p) { got += p.get<int>(); });
  bus.publish("test:topic", 5);
  bus.publish("other:topic");
  bus.unsubscribe(id);
  bus.publish("test:topic", 5);
  bus.setWakeHook(nullptr);
  CHECK(got == 5);
  CHECK(wakes == 3);
}

TEST_CASE("MainQueue runs posted work in order on drain") {
  auto& q = MainQueue::instance();
  std::vector<int> order;
  std::thread t([&] { for (int i = 0; i < 3; ++i) q.post([&order, i] { order.push_back(i); }); });
  t.join();
  CHECK(q.drain() == 3);
  CHECK(order == std::vector<int>{0, 1, 2});
  CHECK(q.empty());
}
