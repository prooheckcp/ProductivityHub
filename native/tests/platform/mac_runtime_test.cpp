// macOS runtime checks of the real implementations. Safe by construction: no
// login item is changed, secrets use a test service and a per-run key, and
// nothing captures the screen.
#include <doctest/doctest.h>

#if defined(__APPLE__)

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

#include <shiba/platform/app.hpp>
#include <shiba/platform/app_icons.hpp>
#include <shiba/platform/foreground.hpp>
#include <shiba/platform/login_item.hpp>
#include <shiba/platform/notifications.hpp>
#include <shiba/platform/overlay.hpp>
#include <shiba/platform/secrets.hpp>
#include <shiba/platform/url_scheme.hpp>

using namespace shiba::platform;

namespace {

std::uint32_t readBe32(const std::vector<std::uint8_t>& b, size_t off) {
  return (std::uint32_t(b[off]) << 24) | (std::uint32_t(b[off + 1]) << 16) | (std::uint32_t(b[off + 2]) << 8) |
         std::uint32_t(b[off + 3]);
}

}  // namespace

TEST_CASE("foreground watcher reports the current app on a background thread") {
  auto direct = queryForegroundApp();
  REQUIRE(direct.has_value());
  CHECK_FALSE(direct->name.empty());
  CHECK(direct->name.find(".app") == std::string::npos);
  if (!direct->path.empty()) CHECK(direct->path.back() != '/');
  MESSAGE("foreground: " << direct->name << " | " << direct->path);

  std::mutex m;
  std::condition_variable cv;
  std::optional<ForegroundApp> got;
  bool called = false;
  std::thread::id callbackThread;

  ForegroundWatcher watcher;
  REQUIRE(watcher.start([&](const std::optional<ForegroundApp>& app) {
    std::lock_guard<std::mutex> lock(m);
    got = app;
    called = true;
    callbackThread = std::this_thread::get_id();
    cv.notify_all();
  }));
  {
    std::unique_lock<std::mutex> lock(m);
    REQUIRE(cv.wait_for(lock, std::chrono::seconds(5), [&] { return called; }));
    REQUIRE(got.has_value());
    CHECK_FALSE(got->name.empty());
    CHECK(callbackThread != std::this_thread::get_id());
  }
  CHECK(watcher.running());
  CHECK(watcher.current() == got);
  watcher.stop();
  CHECK_FALSE(watcher.running());
  watcher.stop();  // idempotent

  double idle = idleSeconds();
  CHECK(idle >= 0.0);
}

TEST_CASE("Calculator icon is a 64x64 PNG") {
  for (const char* path : {"/System/Applications/Calculator.app", "/System/Applications/Calculator.app/"}) {
    auto png = appIconPng(path);
    REQUIRE(png.has_value());
    REQUIRE(png->size() > 33);
    static const std::uint8_t kSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    CHECK(std::memcmp(png->data(), kSig, 8) == 0);
    CHECK(std::memcmp(png->data() + 12, "IHDR", 4) == 0);
    CHECK(readBe32(*png, 16) == 64);
    CHECK(readBe32(*png, 20) == 64);
  }
  CHECK_FALSE(appIconPng("/System/Applications/Missing Thing.app").has_value());
  CHECK_FALSE(appIconPng("/bin/ls").has_value());
  CHECK_FALSE(appIconPng("").has_value());
}

TEST_CASE("Keychain round trip under a test service") {
  const std::string service = "com.shibatracker.app.test";
  std::random_device rd;
  // Per-run key: a leftover from an aborted run is never read by a rebuilt
  // binary (which would trigger a Keychain access prompt).
  const std::string key = "roundtrip-" + std::to_string(rd());
  CHECK(secretsAvailable());
  CHECK_FALSE(getSecret(key, service).has_value());
  const std::string value = "{\"token\":\"abc\xE2\x9C\x93\",\"n\":1}";
  REQUIRE(setSecret(key, value, service));
  CHECK(getSecret(key, service) == value);
  CHECK(setSecret(key, "second", service));  // update in place
  CHECK(getSecret(key, service) == "second");
  CHECK(deleteSecret(key, service));
  CHECK_FALSE(getSecret(key, service).has_value());
  CHECK(deleteSecret(key, service));  // already gone
}

TEST_CASE("notifications degrade gracefully when unbundled") {
  CHECK_FALSE(notificationsSupported());
  initNotifications([](const std::string&) {});
  CHECK_FALSE(notify("Task due soon", "Write tests"));
  CHECK_FALSE(notify("Alarm", "Wake", std::string("open:clock")));
  shutdownNotifications();
}

TEST_CASE("login item reads only; launch flags") {
  // Read-only: never register a login item on this machine.
  CHECK(loginItemStatus() == LoginItemStatus::Unsupported);  // unbundled test binary
  CHECK_FALSE(isLoginItemEnabled());
  char arg0[] = "shiba";
  char hidden[] = "--hidden";
  char* withHidden[] = {arg0, hidden};
  char* plain[] = {arg0};
  CHECK(wasLaunchedHidden(2, withHidden));
  CHECK_FALSE(wasLaunchedHidden(1, plain));
  CHECK_FALSE(currentExecutablePath().empty());
}

TEST_CASE("url scheme and single instance are no-ops on macOS") {
  CHECK(registerUrlScheme());
  SingleInstance a, b;
  CHECK(a.acquire({"x"}, nullptr, "com.shibatracker.app.test"));
  CHECK(b.acquire({"y"}, nullptr, "com.shibatracker.app.test"));
}

TEST_CASE("overlay functions reject invalid handles") {
  CHECK_FALSE(configureOverlayWindow(NativeWindow{}));
  CHECK_FALSE(setClickThrough(NativeWindow{}, true));
  CHECK_FALSE(showWithoutActivating(NativeWindow{}));
  CHECK_FALSE(NativeWindow{}.valid());
  CHECK(NativeWindow::fromX11(reinterpret_cast<void*>(1), 5).valid());
}

TEST_CASE("main run loop pump returns on time") {
  auto t0 = std::chrono::steady_clock::now();
  runMainRunLoopFor(0.1);
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  CHECK(ms >= 90);
  CHECK(ms < 2000);
}

#endif
