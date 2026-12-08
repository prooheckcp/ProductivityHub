// The Unix-socket single-instance lock used on Linux, exercised on any POSIX system.
#include <doctest/doctest.h>

#if !defined(_WIN32)

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <random>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "common/unix_single_instance.hpp"

namespace fs = std::filesystem;
using shiba::platform::detail::UnixSingleInstance;

namespace {

fs::path socketPath() {
  std::random_device rd;
  // sun_path is short (104 bytes on macOS): keep the name small.
  return fs::path("/tmp") / ("shiba-si-" + std::to_string(rd() % 1000000) + ".sock");
}

}  // namespace

TEST_CASE("second instance forwards argv to the primary") {
  fs::path path = socketPath();
  std::mutex m;
  std::condition_variable cv;
  std::vector<std::string> received;

  UnixSingleInstance primary;
  REQUIRE(primary.acquire(path, {"first"}, [&](const std::vector<std::string>& args) {
    std::lock_guard<std::mutex> lock(m);
    received = args;
    cv.notify_all();
  }));

  UnixSingleInstance second;
  std::vector<std::string> args{"/usr/bin/shiba", "shibatrack://auth?code=1"};
  CHECK_FALSE(second.acquire(path, args, nullptr));

  std::unique_lock<std::mutex> lock(m);
  CHECK(cv.wait_for(lock, std::chrono::seconds(5), [&] { return !received.empty(); }));
  CHECK(received == args);
  lock.unlock();

  primary.release();
  CHECK_FALSE(fs::exists(path));
}

TEST_CASE("a stale socket file left by a crashed primary is replaced") {
  fs::path path = socketPath();
  {
    // Bind and close without unlinking: what a crash leaves behind.
    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path.c_str());
    REQUIRE(::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    ::close(fd);
  }
  REQUIRE(fs::exists(path));
  UnixSingleInstance primary;
  CHECK(primary.acquire(path, {}, [](const std::vector<std::string>&) {}));
  primary.release();
  CHECK_FALSE(fs::exists(path));
}

#endif
