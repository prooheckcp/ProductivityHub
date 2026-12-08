// Launch at login. Port of src/main/loginItem.ts.
//  mac: SMAppService.mainAppService (macOS 13+; unsupported on 12).
//  win: HKCU\Software\Microsoft\Windows\CurrentVersion\Run value
//       "com.shibatracker.app" (the name Electron used, so the switch replaces
//       the old entry) = "\"<exe>\" --hidden".
//  linux: $XDG_CONFIG_HOME/autostart/shiba-track.desktop with
//       Exec="<exe>" --hidden. (The Electron app did nothing on Linux.)
#pragma once

#include <string>
#include <string_view>

namespace shiba::platform {

inline constexpr std::string_view kHiddenArg = "--hidden";

enum class LoginItemStatus {
  Enabled,
  Disabled,
  RequiresApproval,  // mac: registered, waiting for the user in System Settings
  Unsupported,       // mac 12, or not running from an app bundle
};

LoginItemStatus loginItemStatus();
// True only for LoginItemStatus::Enabled.
bool isLoginItemEnabled();
// TS applyLoginItemSetting(enabled). Returns false when the OS refused.
bool setLoginItemEnabled(bool enabled);

// Call before SDL_Init on macOS: records whether this launch came from the login
// item (the launch Apple Event carries keyAELaunchedAsLogInItem). No-op
// elsewhere.
void beginLaunchObservation();
// TS wasLaunchedHidden(): mac uses the observation above; win and linux look
// for kHiddenArg in argv.
bool wasLaunchedHidden(int argc, char** argv);

// Absolute path of the running executable (linux: $APPIMAGE when set).
std::string currentExecutablePath();

}  // namespace shiba::platform
