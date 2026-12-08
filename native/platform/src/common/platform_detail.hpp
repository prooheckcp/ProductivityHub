// Pure helpers shared by the per-OS implementations. Private to shiba_platform
// (tests include it directly). No OS calls beyond std::filesystem and getenv,
// so everything here is unit-tested on every system.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shiba::platform::detail {

// ---- strings -------------------------------------------------------------
// TS rawName.replace(/\.app$/i, '').
std::string stripDotApp(std::string_view name);
// Removes trailing '/' (keeps a lone "/").
std::string stripTrailingSlash(std::string_view path);
bool endsWithNoCase(std::string_view s, std::string_view suffix);

// ---- single-instance wire format ----------------------------------------
// argv joined with '\0'; the primary splits it back.
std::string encodeArgs(const std::vector<std::string>& args);
std::vector<std::string> decodeArgs(std::string_view data);

// ---- Windows command lines (pure string building) ------------------------
// Quotes one argument for CommandLineToArgvW / the MSVC CRT rules.
std::string windowsQuoteArg(std::string_view arg);
// HKCU Run value: "\"<exe>\" --hidden".
std::string windowsRunCommand(std::string_view exePath);
// HKCU\Software\Classes\shibatrack\shell\open\command: "\"<exe>\" \"%1\"".
std::string windowsUrlOpenCommand(std::string_view exePath);

// ---- XDG / desktop entries -----------------------------------------------
std::filesystem::path xdgConfigHome();          // $XDG_CONFIG_HOME or ~/.config
std::filesystem::path xdgDataHome();            // $XDG_DATA_HOME or ~/.local/share
std::vector<std::filesystem::path> xdgDataDirs();  // data home + $XDG_DATA_DIRS
std::filesystem::path xdgRuntimeDir();          // $XDG_RUNTIME_DIR, else temp dir

// Quotes one Exec argument per the Desktop Entry spec, including the extra
// backslash escaping a string value needs.
std::string desktopExecArg(std::string_view arg);

inline constexpr std::string_view kAutostartFileName = "shiba-track.desktop";
inline constexpr std::string_view kUrlHandlerDesktopId = "shibatrack-handler.desktop";

std::string autostartDesktopEntry(std::string_view exePath);
std::string urlHandlerDesktopEntry(std::string_view exePath);
// Whether an autostart file's content leaves it enabled (no Hidden=true,
// no X-GNOME-Autostart-enabled=false).
bool autostartContentEnabled(std::string_view content);

// Writes via a temp file and rename, creating parent directories.
bool writeFileAtomic(const std::filesystem::path& path, std::string_view content);
std::optional<std::string> readFile(const std::filesystem::path& path);

// Returns `content` (a mimeapps.list) with `mime=desktopId` set under
// [Default Applications], keeping every other line.
std::string setMimeDefault(std::string_view content, std::string_view mime,
                           std::string_view desktopId);

// Value of `key` in the [Desktop Entry] group, unlocalised.
std::optional<std::string> desktopEntryValue(std::string_view content, std::string_view key);
// First token of an Exec/TryExec value with quotes removed.
std::string execProgram(std::string_view exec);

// Linux login item and URL handler files, rooted at explicit XDG folders so
// tests can point them at scratch directories.
bool setAutostartFile(const std::filesystem::path& configHome, std::string_view exePath, bool enabled);
bool autostartFileEnabled(const std::filesystem::path& configHome);
bool writeUrlHandlerFiles(const std::filesystem::path& dataHome, const std::filesystem::path& configHome,
                          std::string_view exePath);

// Linux icon lookup: finds the .desktop entry whose Exec/TryExec program matches
// `exePath` (full path, or basename) and resolves its Icon key to a PNG in the
// hicolor theme (64x64 preferred) or pixmaps. Returns the PNG file path.
std::optional<std::filesystem::path> findDesktopIconPng(
    const std::string& exePath, const std::vector<std::filesystem::path>& dataDirs);

}  // namespace shiba::platform::detail
