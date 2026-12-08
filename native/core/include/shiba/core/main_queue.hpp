// Work posted from any thread to run on the UI thread. The UI loop calls drain()
// at the start of every frame. post() calls the wake hook so the loop wakes.
#pragma once

#include <functional>
#include <mutex>
#include <vector>

namespace shiba::core {

class MainQueue {
 public:
  static MainQueue& instance();

  void post(std::function<void()> fn);
  // Runs everything queued so far, in order. Returns how many ran. UI thread only.
  size_t drain();
  bool empty();
  void setWakeHook(std::function<void()> hook);

 private:
  std::mutex mutex_;
  std::vector<std::function<void()>> queue_;
  std::function<void()> wake_;
};

}  // namespace shiba::core
