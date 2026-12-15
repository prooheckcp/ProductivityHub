#include "shiba/core/events.hpp"

#include <algorithm>

namespace shiba::core {

EventBus& EventBus::instance() {
  static EventBus bus;
  return bus;
}

EventBus::SubscriptionId EventBus::subscribe(const std::string& topic, Handler handler) {
  std::lock_guard<std::mutex> lock(mutex_);
  const SubscriptionId id = nextId_++;
  handlers_[topic].push_back({id, std::move(handler)});
  return id;
}

void EventBus::unsubscribe(SubscriptionId id) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& [topic, list] : handlers_) {
    list.erase(std::remove_if(list.begin(), list.end(), [id](const Entry& e) { return e.id == id; }), list.end());
  }
}

void EventBus::publish(const std::string& topic, const nlohmann::json& payload) {
  std::vector<Handler> toCall;
  std::function<void()> wake;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = handlers_.find(topic);
    if (it != handlers_.end()) {
      for (const auto& e : it->second) toCall.push_back(e.handler);
    }
    wake = wake_;
  }
  // Call outside the lock so handlers may subscribe/publish themselves.
  for (const auto& h : toCall) h(payload);
  if (wake) wake();
}

void EventBus::setWakeHook(std::function<void()> hook) {
  std::lock_guard<std::mutex> lock(mutex_);
  wake_ = std::move(hook);
}


}  // namespace shiba::core
