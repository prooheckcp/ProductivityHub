// Windows notifications as Shell_NotifyIcon balloons (Windows 10/11 show them
// as toasts). A hidden notify icon is added for each notification and removed
// when the balloon closes, so it does not sit next to the SDL tray icon.
#include <shiba/platform/notifications.hpp>

#include <windows.h>
#include <shellapi.h>

#include <future>
#include <memory>
#include <mutex>
#include <thread>

#include "win/win_util.hpp"

namespace shiba::platform {

namespace {

constexpr UINT kMsgNotify = WM_APP + 1;  // lParam: Pending*
constexpr UINT kMsgTray = WM_APP + 2;    // notify icon callback
constexpr UINT kIconId = 1;
const wchar_t* kWindowClass = L"ShibaTrackNotificationHost";

struct Pending {
  std::wstring title;
  std::wstring body;
  std::optional<std::string> actionId;
};

std::mutex gMutex;
NotificationClickHandler gHandler;
std::thread gThread;
HWND gWindow = nullptr;

// Owned by the host thread.
bool gIconAdded = false;
std::optional<std::string> gCurrentAction;
HICON gIcon = nullptr;

void copyTruncated(wchar_t* dst, size_t cap, const std::wstring& src) {
  size_t n = src.size() < cap - 1 ? src.size() : cap - 1;
  wmemcpy(dst, src.data(), n);
  dst[n] = L'\0';
}

NOTIFYICONDATAW baseData(HWND hwnd) {
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = hwnd;
  nid.uID = kIconId;
  return nid;
}

void removeIcon(HWND hwnd) {
  if (!gIconAdded) return;
  NOTIFYICONDATAW nid = baseData(hwnd);
  Shell_NotifyIconW(NIM_DELETE, &nid);
  gIconAdded = false;
}

void showBalloon(HWND hwnd, const Pending& p) {
  NOTIFYICONDATAW nid = baseData(hwnd);
  if (!gIconAdded) {
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kMsgTray;
    nid.hIcon = gIcon;
    copyTruncated(nid.szTip, ARRAYSIZE(nid.szTip), L"Shiba Track");
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) return;
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    gIconAdded = true;
  }
  nid = baseData(hwnd);
  nid.uFlags = NIF_INFO;
  copyTruncated(nid.szInfoTitle, ARRAYSIZE(nid.szInfoTitle), p.title);
  copyTruncated(nid.szInfo, ARRAYSIZE(nid.szInfo), p.body.empty() ? std::wstring(L" ") : p.body);
  nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
  nid.hBalloonIcon = gIcon;
  gCurrentAction = p.actionId;
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

LRESULT CALLBACK hostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case kMsgNotify: {
      std::unique_ptr<Pending> p(reinterpret_cast<Pending*>(lParam));
      showBalloon(hwnd, *p);
      return 0;
    }
    case kMsgTray:
      // NOTIFYICON_VERSION_4: the event is in LOWORD(lParam).
      switch (LOWORD(lParam)) {
        case NIN_BALLOONUSERCLICK: {
          std::optional<std::string> action = gCurrentAction;
          NotificationClickHandler handler;
          {
            std::lock_guard<std::mutex> lock(gMutex);
            handler = gHandler;
          }
          if (action && handler) handler(*action);
          removeIcon(hwnd);
          return 0;
        }
        case NIN_BALLOONTIMEOUT:
        case NIN_BALLOONHIDE:
          removeIcon(hwnd);
          return 0;
        default:
          return 0;
      }
    case WM_CLOSE:
      removeIcon(hwnd);
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcW(hwnd, msg, wParam, lParam);
  }
}

HICON loadAppIcon() {
  // The exe's first icon resource (the app icon), else the stock one.
  HICON small = nullptr;
  std::wstring exe = detail::moduleFileName();
  if (!exe.empty() && ExtractIconExW(exe.c_str(), 0, nullptr, &small, 1) > 0 && small) return small;
  return LoadIconW(nullptr, MAKEINTRESOURCEW(32512));  // IDI_APPLICATION, whatever UNICODE says
}

// Starts the host thread on first use. Caller holds gMutex.
HWND ensureHost() {
  if (gWindow) return gWindow;
  std::promise<HWND> ready;
  std::future<HWND> readyFuture = ready.get_future();
  gThread = std::thread([&ready] {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hostProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClass;
    RegisterClassExW(&wc);
    gIcon = loadAppIcon();
    // A hidden top-level window (never shown) receives the icon callbacks.
    HWND hwnd = CreateWindowExW(0, kWindowClass, L"Shiba Track", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance,
                                nullptr);
    ready.set_value(hwnd);
    if (!hwnd) return;
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    UnregisterClassW(kWindowClass, instance);
  });
  gWindow = readyFuture.get();
  if (!gWindow) gThread.join();
  return gWindow;
}

}  // namespace

bool notificationsSupported() { return true; }

void initNotifications(NotificationClickHandler onClick) {
  std::lock_guard<std::mutex> lock(gMutex);
  gHandler = std::move(onClick);
}

bool notify(const std::string& title, const std::string& body, const std::optional<std::string>& actionId) {
  std::lock_guard<std::mutex> lock(gMutex);
  HWND hwnd = ensureHost();
  if (!hwnd) return false;
  auto* p = new Pending{detail::widen(title), detail::widen(body), actionId};
  if (!PostMessageW(hwnd, kMsgNotify, 0, reinterpret_cast<LPARAM>(p))) {
    delete p;
    return false;
  }
  return true;
}

void shutdownNotifications() {
  std::lock_guard<std::mutex> lock(gMutex);
  if (!gWindow) return;
  PostMessageW(gWindow, WM_CLOSE, 0, 0);
  if (gThread.joinable()) gThread.join();
  gWindow = nullptr;
}

}  // namespace shiba::platform
