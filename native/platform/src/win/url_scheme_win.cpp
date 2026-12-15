#include <shiba/platform/url_scheme.hpp>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#include <shiba/platform/login_item.hpp>

#include "common/platform_detail.hpp"
#include "win/win_util.hpp"

namespace shiba::platform {

namespace {

bool setString(HKEY root, const std::wstring& subkey, const wchar_t* name, const std::wstring& value) {
  return RegSetKeyValueW(root, subkey.c_str(), name, REG_SZ, value.c_str(),
                         static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

// One pipe per user and session: \\.\pipe\<name>-<user>-<session>.
std::wstring pipeName(std::string_view name) {
  wchar_t user[256] = L"user";
  DWORD userLen = ARRAYSIZE(user);
  GetUserNameW(user, &userLen);
  DWORD session = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  return L"\\\\.\\pipe\\" + detail::widen(name) + L"-" + user + L"-" + std::to_wstring(session);
}

bool forwardArgs(const std::wstring& pipe, const std::vector<std::string>& args) {
  const std::string payload = detail::encodeArgs(args);
  for (int attempt = 0; attempt < 10; ++attempt) {
    HANDLE h = CreateFileW(pipe.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      if (GetLastError() == ERROR_PIPE_BUSY) {
        WaitNamedPipeW(pipe.c_str(), 1000);
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      continue;
    }
    // Lets the primary bring its window to the front (SDL_RaiseWindow).
    ULONG serverPid = 0;
    if (GetNamedPipeServerProcessId(h, &serverPid)) AllowSetForegroundWindow(serverPid);
    size_t off = 0;
    bool ok = true;
    while (off < payload.size()) {
      DWORD written = 0;
      DWORD chunk = static_cast<DWORD>(std::min<size_t>(payload.size() - off, 64 * 1024));
      if (!WriteFile(h, payload.data() + off, chunk, &written, nullptr)) {
        ok = false;
        break;
      }
      off += written;
    }
    FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
  }
  return false;
}

}  // namespace

bool registerUrlScheme() {
  // Same keys Electron's setAsDefaultProtocolClient writes.
  const std::wstring exe = detail::moduleFileName();
  if (exe.empty()) return false;
  const std::wstring base = L"Software\\Classes\\" + detail::widen(kUrlScheme);
  bool ok = setString(HKEY_CURRENT_USER, base, nullptr, L"URL:" + detail::widen(kUrlScheme));
  ok = ok && setString(HKEY_CURRENT_USER, base, L"URL Protocol", L"");
  ok = ok && setString(HKEY_CURRENT_USER, base + L"\\DefaultIcon", nullptr, L"\"" + exe + L"\",0");
  ok = ok && setString(HKEY_CURRENT_USER, base + L"\\shell\\open\\command", nullptr,
                       detail::widen(detail::windowsUrlOpenCommand(detail::narrow(exe))));
  return ok;
}

bool installDeepLinkHandler(std::function<void(const std::string& url)>) { return false; }

struct SingleInstance::Impl {
  HANDLE pipe = INVALID_HANDLE_VALUE;
  HANDLE stopEvent = nullptr;
  std::thread thread;
  ArgsHandler onArgs;

  // Waits for `ov` to finish or for stop. Returns false on stop/timeout (I/O
  // cancelled and drained, so `ov` may go out of scope).
  bool waitIo(OVERLAPPED& ov, DWORD timeoutMs) {
    HANDLE events[2] = {ov.hEvent, stopEvent};
    DWORD w = WaitForMultipleObjects(2, events, FALSE, timeoutMs);
    if (w == WAIT_OBJECT_0) return true;
    CancelIoEx(pipe, &ov);
    DWORD ignored = 0;
    GetOverlappedResult(pipe, &ov, &ignored, TRUE);
    return false;
  }

  void serve() {
    HANDLE ioEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ioEvent) return;
    while (WaitForSingleObject(stopEvent, 0) != WAIT_OBJECT_0) {
      OVERLAPPED ov{};
      ov.hEvent = ioEvent;
      ResetEvent(ioEvent);
      BOOL connected = ConnectNamedPipe(pipe, &ov);
      DWORD err = connected ? ERROR_SUCCESS : GetLastError();
      if (!connected && err == ERROR_IO_PENDING) {
        if (!waitIo(ov, INFINITE)) break;
      } else if (!connected && err != ERROR_PIPE_CONNECTED) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        continue;
      }

      std::string data;
      char buf[4096];
      bool stopping = false;
      while (data.size() < (1u << 20)) {
        OVERLAPPED rov{};
        rov.hEvent = ioEvent;
        ResetEvent(ioEvent);
        DWORD n = 0;
        BOOL ok = ReadFile(pipe, buf, sizeof(buf), nullptr, &rov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
          // A client that never closes must not hang the listener.
          if (!waitIo(rov, 2000)) {
            stopping = WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0;
            break;
          }
        } else if (!ok) {
          break;  // ERROR_BROKEN_PIPE: the client finished
        }
        if (!GetOverlappedResult(pipe, &rov, &n, FALSE) || n == 0) break;
        data.append(buf, n);
      }
      DisconnectNamedPipe(pipe);
      if (stopping) break;
      if (onArgs) onArgs(detail::decodeArgs(data));
    }
    CloseHandle(ioEvent);
  }
};

SingleInstance::SingleInstance() : impl_(std::make_unique<Impl>()) {}
SingleInstance::~SingleInstance() { release(); }

bool SingleInstance::acquire(const std::vector<std::string>& args, ArgsHandler onSecondInstance,
                             std::string_view name) {
  release();
  const std::wstring pipe = pipeName(name);
  // FILE_FLAG_FIRST_PIPE_INSTANCE makes the pipe itself the lock: creation
  // fails with ERROR_ACCESS_DENIED while another process owns the name.
  HANDLE h = CreateNamedPipeW(pipe.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED,
                              PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 0,
                              64 * 1024, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    DWORD err = GetLastError();
    if (err == ERROR_ACCESS_DENIED || err == ERROR_PIPE_BUSY) {
      forwardArgs(pipe, args);
      return false;
    }
    return true;  // could not lock at all: run anyway
  }
  impl_->pipe = h;
  impl_->stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  impl_->onArgs = std::move(onSecondInstance);
  Impl* impl = impl_.get();
  impl_->thread = std::thread([impl] { impl->serve(); });
  return true;
}

void SingleInstance::release() {
  if (impl_->pipe == INVALID_HANDLE_VALUE) return;
  if (impl_->stopEvent) SetEvent(impl_->stopEvent);
  if (impl_->thread.joinable()) impl_->thread.join();
  CloseHandle(impl_->pipe);
  impl_->pipe = INVALID_HANDLE_VALUE;
  if (impl_->stopEvent) CloseHandle(impl_->stopEvent);
  impl_->stopEvent = nullptr;
}

}  // namespace shiba::platform
