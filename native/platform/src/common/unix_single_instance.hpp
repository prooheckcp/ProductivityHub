// Single-instance lock over a Unix domain socket. Used by the Linux
// SingleInstance; compiled on every POSIX system so it is tested on macOS too.
#pragma once

#if !defined(_WIN32)

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace shiba::platform::detail {

class UnixSingleInstance {
 public:
  using ArgsHandler = std::function<void(const std::vector<std::string>&)>;

  ~UnixSingleInstance();

  // Binds `socketPath`. If another live process holds it, sends `args` there
  // and returns false. A stale socket file (no listener) is replaced.
  bool acquire(const std::filesystem::path& socketPath, const std::vector<std::string>& args,
               ArgsHandler onArgs);
  void release();

 private:
  void listenLoop();

  std::filesystem::path path_;
  int listenFd_ = -1;
  int wakePipe_[2] = {-1, -1};
  std::thread thread_;
  ArgsHandler onArgs_;
};

// Connects to `socketPath` and sends `args`. True when a listener took them.
bool unixSendArgs(const std::filesystem::path& socketPath, const std::vector<std::string>& args);

}  // namespace shiba::platform::detail

#endif
