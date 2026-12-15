#include <shiba/platform/login_item.hpp>

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <optional>
#include <vector>

#include "common/platform_detail.hpp"
#include "win/win_util.hpp"

namespace shiba::platform {

namespace {

const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kApprovedKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
// Electron's default value name is the AppUserModelId, which index.ts sets to
// the bundle id; reusing it replaces the Electron entry on upgrade.
const wchar_t* kValueName = L"com.shibatracker.app";

std::wstring lower(std::wstring s) {
  std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
  return s;
}

std::optional<std::wstring> readRunValue() {
  DWORD bytes = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS)
    return std::nullopt;
  std::wstring value(bytes / sizeof(wchar_t) + 1, L'\0');
  if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, nullptr, value.data(), &bytes) !=
      ERROR_SUCCESS)
    return std::nullopt;
  value.resize(wcslen(value.c_str()));
  return value;
}

// Task Manager's "Disable" writes a binary value whose first byte is odd.
bool disabledInTaskManager() {
  BYTE data[16] = {};
  DWORD bytes = sizeof(data);
  if (RegGetValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName, RRF_RT_REG_BINARY, nullptr, data, &bytes) !=
      ERROR_SUCCESS)
    return false;
  return bytes > 0 && (data[0] & 1) != 0;
}

}  // namespace

LoginItemStatus loginItemStatus() {
  auto value = readRunValue();
  if (!value) return LoginItemStatus::Disabled;
  // An entry for another install location does not launch this exe.
  if (lower(*value).find(lower(detail::moduleFileName())) == std::wstring::npos) return LoginItemStatus::Disabled;
  return disabledInTaskManager() ? LoginItemStatus::Disabled : LoginItemStatus::Enabled;
}

bool isLoginItemEnabled() { return loginItemStatus() == LoginItemStatus::Enabled; }

bool setLoginItemEnabled(bool enabled) {
  if (enabled) {
    // TS: args: ['--hidden'] on Windows.
    const std::wstring command = detail::widen(detail::windowsRunCommand(currentExecutablePath()));
    LSTATUS rc = RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName, REG_SZ, command.c_str(),
                                 static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    if (rc != ERROR_SUCCESS) return false;
    // Clear a stale Task Manager "disabled" mark so the setting takes effect.
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kApprovedKey, kValueName);
    return true;
  }
  LSTATUS rc = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kValueName);
  return rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
}

void beginLaunchObservation() {}

bool wasLaunchedHidden(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (argv[i] && std::string_view(argv[i]) == kHiddenArg) return true;
  }
  return false;
}

std::string currentExecutablePath() { return detail::narrow(detail::moduleFileName()); }

}  // namespace shiba::platform
