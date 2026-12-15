#include <shiba/platform/foreground.hpp>

#include <windows.h>
#include <tlhelp32.h>

#include <future>
#include <mutex>
#include <thread>

#include "common/platform_detail.hpp"
#include "win/win_util.hpp"

namespace shiba::platform {

namespace {

// Get-Process' ProcessName: the image file name without ".exe".
std::string processNameFromPath(const std::wstring& path) {
  size_t slash = path.find_last_of(L"\\/");
  std::string file = detail::narrow(slash == std::wstring::npos ? path : path.substr(slash + 1));
  if (detail::endsWithNoCase(file, ".exe")) file.resize(file.size() - 4);
  return file;
}

std::wstring exeNameFromSnapshot(DWORD pid) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return {};
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  std::wstring name;
  for (BOOL ok = Process32FirstW(snap, &entry); ok; ok = Process32NextW(snap, &entry)) {
    if (entry.th32ProcessID == pid) {
      name = entry.szExeFile;
      break;
    }
  }
  CloseHandle(snap);
  return name;
}

std::optional<ForegroundApp> appForWindow(HWND hwnd) {
  // TS: GetForegroundWindow -> GetWindowThreadProcessId -> Get-Process. With no
  // foreground window (locked screen, desktop switching) the TS ended up on pid
  // 0 ("Idle"); reporting nothing ends the session instead.
  if (!hwnd) return std::nullopt;
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid == 0) return std::nullopt;
  ForegroundApp app;
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (process) {
    std::wstring buf(32768, L'\0');
    DWORD size = static_cast<DWORD>(buf.size());
    if (QueryFullProcessImageNameW(process, 0, buf.data(), &size)) {
      buf.resize(size);
      app.path = detail::narrow(buf);
      app.name = processNameFromPath(buf);
    }
    CloseHandle(process);
  }
  if (app.name.empty()) {
    // Elevated or protected process: Get-Process still had the name, but $p.Path
    // threw, so the TS stored path null.
    std::wstring exe = exeNameFromSnapshot(pid);
    if (exe.empty()) return std::nullopt;
    app.name = processNameFromPath(exe);
  }
  return app;
}

}  // namespace

struct ForegroundWatcher::Impl {
  std::mutex mutex;
  Callback callback;
  std::optional<ForegroundApp> current;
  bool hasReported = false;
  bool running = false;
  std::thread thread;
  DWORD threadId = 0;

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
};

namespace {

// WINEVENT_OUTOFCONTEXT callbacks run on the thread that installed the hook,
// so each watcher thread knows its Impl through a thread_local.
thread_local ForegroundWatcher::Impl* tWatcher = nullptr;

void CALLBACK onWinEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
  if (tWatcher) tWatcher->deliver(appForWindow(GetForegroundWindow()));
}

}  // namespace

ForegroundWatcher::ForegroundWatcher() : impl_(std::make_unique<Impl>()) {}
ForegroundWatcher::~ForegroundWatcher() { stop(); }

bool ForegroundWatcher::start(Callback callback) {
  stop();
  Impl* impl = impl_.get();
  {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->callback = std::move(callback);
    impl->running = true;
    impl->hasReported = false;
    impl->current.reset();
  }
  std::promise<bool> ready;
  std::future<bool> readyFuture = ready.get_future();
  impl->thread = std::thread([impl, &ready] {
    tWatcher = impl;
    MSG msg;
    // Creates this thread's message queue before anyone posts WM_QUIT to it.
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    impl->threadId = GetCurrentThreadId();
    HWINEVENTHOOK fg = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, onWinEvent, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
    // Restoring a minimized window does not always raise EVENT_SYSTEM_FOREGROUND.
    HWINEVENTHOOK minEnd = SetWinEventHook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND, nullptr, onWinEvent,
                                           0, 0, WINEVENT_OUTOFCONTEXT);
    ready.set_value(fg != nullptr);
    if (fg) {
      impl->deliver(appForWindow(GetForegroundWindow()));
      while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
    if (minEnd) UnhookWinEvent(minEnd);
    if (fg) UnhookWinEvent(fg);
    tWatcher = nullptr;
  });
  if (!readyFuture.get()) {
    impl->thread.join();
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->running = false;
    impl->callback = nullptr;
    return false;
  }
  return true;
}

void ForegroundWatcher::stop() {
  Impl* impl = impl_.get();
  if (!impl->thread.joinable()) return;
  {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->running = false;
  }
  PostThreadMessageW(impl->threadId, WM_QUIT, 0, 0);
  impl->thread.join();
  impl->threadId = 0;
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

std::optional<ForegroundApp> queryForegroundApp() { return appForWindow(GetForegroundWindow()); }

double idleSeconds() {
  LASTINPUTINFO info{};
  info.cbSize = sizeof(info);
  if (!GetLastInputInfo(&info)) return 0;
  // Unsigned subtraction handles the 49.7-day tick wrap.
  DWORD elapsed = GetTickCount() - info.dwTime;
  return static_cast<double>(elapsed) / 1000.0;
}

}  // namespace shiba::platform
