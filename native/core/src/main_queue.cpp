#include "shiba/core/main_queue.hpp"

namespace shiba::core {

MainQueue& MainQueue::instance() {
  static MainQueue q;
  return q;
}

void MainQueue::post(std::function<void()> fn) {
  std::function<void()> wake;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(std::move(fn));
    wake = wake_;
  }
  if (wake) wake();
}

size_t MainQueue::drain() {
  std::vector<std::function<void()>> batch;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    batch.swap(queue_);
  }
  for (auto& fn : batch) fn();
  return batch.size();
}

bool MainQueue::empty() {
  std::lock_guard<std::mutex> lock(mutex_);
  return queue_.empty();
}

void MainQueue::setWakeHook(std::function<void()> hook) {
  std::lock_guard<std::mutex> lock(mutex_);
  wake_ = std::move(hook);
}

}  // namespace shiba::core
