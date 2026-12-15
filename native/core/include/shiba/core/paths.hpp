// Where the app keeps its data (store/paths.ts + Electron's app.getPath('userData')).
//
//   <userData>                          macOS   ~/Library/Application Support/productivityhub
//                                       Windows %APPDATA%/productivityhub
//                                       Linux   $XDG_CONFIG_HOME/productivityhub (default ~/.config/...)
//   <userData>/auth.json                which identity is active (identity.hpp)
//   <identityRoot> = <userData>                       for guest
//                  = <userData>/accounts/<userId>     for an account
//   <identityRoot>/data/shiba.db        the identity's database (+ the old JSON files)
//   <identityRoot>/images, /attachments files referenced by notes, tasks, timers
//
// SHIBA_USER_DATA_DIR overrides <userData>. Every development run and test sets it.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "shiba/core/models.hpp"

namespace shiba::core {

enum class OsKind { MacOS, Windows, Linux };

// The OS this binary was built for (core/src/infra/os_kind.cpp; the one place in
// core that looks at compiler platform macros).
OsKind currentOsKind();

inline constexpr const char* kAppFolderName = "productivityhub";
inline constexpr const char* kUserDataEnvVar = "SHIBA_USER_DATA_DIR";

// Looks up an environment variable; returns nullopt when unset or empty.
using EnvLookup = std::function<std::optional<std::string>(const char* name)>;
EnvLookup processEnv();

// <userData> for `os` using `env`. nullopt when the needed variables are missing.
std::optional<std::filesystem::path> resolveUserDataDir(OsKind os, const EnvLookup& env);
// Same with the real OS and environment.
std::optional<std::filesystem::path> resolveUserDataDir();

std::filesystem::path authFilePath(const std::filesystem::path& userData);
// identityRoot() from store/identity.ts for a given state.
std::filesystem::path identityRootFor(const std::filesystem::path& userData, const AuthState& state);
std::filesystem::path accountRoot(const std::filesystem::path& userData, const std::string& userId);
std::filesystem::path dataDirOf(const std::filesystem::path& identityRoot);         // <root>/data
std::filesystem::path imagesDirOf(const std::filesystem::path& identityRoot);       // <root>/images
std::filesystem::path attachmentsDirOf(const std::filesystem::path& identityRoot);  // <root>/attachments
std::filesystem::path databasePathOf(const std::filesystem::path& identityRoot);    // <root>/data/shiba.db

}  // namespace shiba::core
