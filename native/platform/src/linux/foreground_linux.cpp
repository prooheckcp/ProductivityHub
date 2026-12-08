// X11 foreground tracking: PropertyNotify on the root window's
// _NET_ACTIVE_WINDOW, then _NET_WM_PID -> /proc/<pid>/exe and comm. Wayland has
// no general API; under XWayland only X11 clients are seen. The Electron app
// tracked nothing on Linux.
#include <shiba/platform/foreground.hpp>

#include <cerrno>
#include <fstream>
#include <mutex>
#include <thread>
#include <unistd.h>

#if defined(SHIBA_HAVE_LINUX_DEPS)
#include <poll.h>
#include "linux/x11_util.hpp"
#if defined(SHIBA_HAVE_XSS)
#include <X11/extensions/scrnsaver.h>
#endif
#endif

namespace shiba::platform {

namespace {

[[maybe_unused]] std::optional<ForegroundApp> appForPid(long pid, const std::string& fallbackName) {
  ForegroundApp app;
  if (pid > 0) {
    const std::string proc = "/proc/" + std::to_string(pid);
    char buf[4096];
    ssize_t n = ::readlink((proc + "/exe").c_str(), buf, sizeof(buf) - 1);
    if (n > 0) app.path.assign(buf, static_cast<size_t>(n));
    std::ifstream comm(proc + "/comm");
    std::getline(comm, app.name);
  }
  if (app.name.empty()) app.name = fallbackName;
  if (app.name.empty()) return std::nullopt;
  return app;
}

}  // namespace

#if defined(SHIBA_HAVE_LINUX_DEPS)

namespace {

struct Atoms {
  Atom activeWindow, wmPid;
  explicit Atoms(Display* d)
      : activeWindow(XInternAtom(d, "_NET_ACTIVE_WINDOW", False)), wmPid(XInternAtom(d, "_NET_WM_PID", False)) {}
};

std::optional<ForegroundApp> resolveActive(Display* d, const Atoms& atoms) {
  Window root = DefaultRootWindow(d);
  auto active = detail::getLongProperty(d, root, atoms.activeWindow, XA_WINDOW);
  if (active.empty() || active[0] == 0) return std::nullopt;
  Window w = static_cast<Window>(active[0]);
  auto pid = detail::getLongProperty(d, w, atoms.wmPid, XA_CARDINAL);
  std::string className;
  XClassHint hint{};
  if (XGetClassHint(d, w, &hint)) {
    if (hint.res_class) className = hint.res_class;
    if (hint.res_name) XFree(hint.res_name);
    if (hint.res_class) XFree(hint.res_class);
  }
  return appForPid(pid.empty() ? 0 : static_cast<long>(pid[0]), className);
}

}  // namespace

struct ForegroundWatcher::Impl {
  mutable std::mutex mutex;
  Callback callback;
  std::optional<ForegroundApp> current;
  bool hasReported = false;
  bool running = false;
  std::thread thread;
  int wake[2] = {-1, -1};
  Display* display = nullptr;

  void deliver(const std::optional<ForegroundApp>& app) {
    Callback cb;
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (!running) return;
      if (hasReported && current == app) return;
      hasReported = true;
      current = app;
      cb = callback;
    }
    if (cb) cb(app);
  }

  void loop() {
    Atoms atoms(display);
    XSelectInput(display, DefaultRootWindow(display), PropertyChangeMask);
    XFlush(display);
    deliver(resolveActive(display, atoms));
    const int xfd = ConnectionNumber(display);
    while (true) {
      while (XPending(display) > 0) {
        XEvent ev;
        XNextEvent(display, &ev);
        if (ev.type == PropertyNotify && ev.xproperty.atom == atoms.activeWindow) {
          deliver(resolveActive(display, atoms));
        }
      }
      pollfd fds[2] = {{xfd, POLLIN, 0}, {wake[0], POLLIN, 0}};
      int n = ::poll(fds, 2, -1);
      if (n < 0 && errno != EINTR) return;
      if (fds[1].revents & POLLIN) return;
      if (fds[0].revents & (POLLHUP | POLLERR)) return;
    }
  }
};

ForegroundWatcher::ForegroundWatcher() : impl_(std::make_unique<Impl>()) {}
ForegroundWatcher::~ForegroundWatcher() { stop(); }

bool ForegroundWatcher::start(Callback callback) {
  stop();
  Impl* impl = impl_.get();
  // XInitThreads is not needed: this connection is used by this thread only.
  impl->display = XOpenDisplay(nullptr);
  if (!impl->display) return false;  // Wayland without XWayland, or no display
  if (::pipe(impl->wake) != 0) {
    XCloseDisplay(impl->display);
    impl->display = nullptr;
    return false;
  }
  detail::X11ErrorTrap::install(impl->display);
  {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->callback = std::move(callback);
    impl->running = true;
    impl->hasReported = false;
    impl->current.reset();
  }
  impl->thread = std::thread([impl] { impl->loop(); });
  return true;
}

void ForegroundWatcher::stop() {
  Impl* impl = impl_.get();
  if (!impl->thread.joinable()) return;
  {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->running = false;
  }
  char c = 1;
  (void)!::write(impl->wake[1], &c, 1);
  impl->thread.join();
  for (int& fd : impl->wake) {
    ::close(fd);
    fd = -1;
  }
  detail::X11ErrorTrap::uninstall(impl->display);
  XCloseDisplay(impl->display);
  impl->display = nullptr;
  std::lock_guard<std::mutex> lock(impl->mutex);
  impl->callback = nullptr;
}

bool ForegroundWatcher::running() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->running;
}

std::optional<ForegroundApp> ForegroundWatcher::current() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->current;
}

std::optional<ForegroundApp> queryForegroundApp() {
  Display* d = XOpenDisplay(nullptr);
  if (!d) return std::nullopt;
  detail::X11ErrorTrap::install(d);
  auto app = resolveActive(d, Atoms(d));
  XSync(d, False);
  detail::X11ErrorTrap::uninstall(d);
  XCloseDisplay(d);
  return app;
}

double idleSeconds() {
#if defined(SHIBA_HAVE_XSS)
  static std::mutex m;
  static Display* d = nullptr;
  std::lock_guard<std::mutex> lock(m);
  if (!d) d = XOpenDisplay(nullptr);
  if (!d) return 0;
  int eventBase = 0, errorBase = 0;
  if (!XScreenSaverQueryExtension(d, &eventBase, &errorBase)) return 0;
  XScreenSaverInfo* info = XScreenSaverAllocInfo();
  if (!info) return 0;
  double seconds = 0;
  if (XScreenSaverQueryInfo(d, DefaultRootWindow(d), info)) seconds = static_cast<double>(info->idle) / 1000.0;
  XFree(info);
  return seconds;
#else
  return 0;
#endif
}

#else  // no X11 at build time

struct ForegroundWatcher::Impl {};
ForegroundWatcher::ForegroundWatcher() : impl_(std::make_unique<Impl>()) {}
ForegroundWatcher::~ForegroundWatcher() = default;
bool ForegroundWatcher::start(Callback) { return false; }
void ForegroundWatcher::stop() {}
bool ForegroundWatcher::running() const { return false; }
std::optional<ForegroundApp> ForegroundWatcher::current() const { return std::nullopt; }
std::optional<ForegroundApp> queryForegroundApp() { return std::nullopt; }
double idleSeconds() { return 0; }

#endif

}  // namespace shiba::platform
