// Application icon extraction. Port of src/main/appIcons.ts.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace shiba::platform {

inline constexpr int kAppIconSize = 64;

// PNG bytes for the icon of the app at `appPath` (a ForegroundApp::path).
//  mac: `.app` bundles only (a trailing slash is accepted), rendered at 64x64
//       pixels from NSWorkspace iconForFile; nullopt for anything else,
//       matching the TS guard.
//  win: shell image of the exe, 64x64, PNG via WIC.
//  linux: the hicolor PNG named by the matching .desktop entry's Icon key,
//       preferring the 64x64 size; PNG files only. The file is returned as is,
//       so it is 64x64 when the theme has that size and otherwise not resized.
// nullopt on any failure. Blocking (file and shell I/O): call from a worker
// thread. Callers cache by path, as the TS did.
std::optional<std::vector<std::uint8_t>> appIconPng(const std::string& appPath);

}  // namespace shiba::platform
