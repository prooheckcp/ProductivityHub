#include "shiba/core/paths.hpp"

#include <cstdlib>

namespace shiba::core {

EnvLookup processEnv() {
  return [](const char* name) -> std::optional<std::string> {
    const char* v = std::getenv(name);
    if (!v || !*v) return std::nullopt;
    return std::string(v);
  };
}

std::optional<std::filesystem::path> resolveUserDataDir(OsKind os, const EnvLookup& env) {
  if (auto overridden = env(kUserDataEnvVar)) return std::filesystem::path(*overridden);
  switch (os) {
    case OsKind::MacOS:
      if (auto home = env("HOME")) {
        return std::filesystem::path(*home) / "Library" / "Application Support" / kAppFolderName;
      }
      return std::nullopt;
    case OsKind::Windows:
      if (auto appData = env("APPDATA")) return std::filesystem::path(*appData) / kAppFolderName;
      return std::nullopt;
    case OsKind::Linux:
      if (auto xdg = env("XDG_CONFIG_HOME")) return std::filesystem::path(*xdg) / kAppFolderName;
      if (auto home = env("HOME")) return std::filesystem::path(*home) / ".config" / kAppFolderName;
      return std::nullopt;
  }
  return std::nullopt;
}

std::optional<std::filesystem::path> resolveUserDataDir() { return resolveUserDataDir(currentOsKind(), processEnv()); }

std::filesystem::path authFilePath(const std::filesystem::path& userData) { return userData / "auth.json"; }

std::filesystem::path accountRoot(const std::filesystem::path& userData, const std::string& userId) {
  return userData / "accounts" / userId;
}

std::filesystem::path identityRootFor(const std::filesystem::path& userData, const AuthState& state) {
  if (state.mode == AuthMode::Account && state.userId && !state.userId->empty()) {
    return accountRoot(userData, *state.userId);
  }
  return userData;
}

std::filesystem::path dataDirOf(const std::filesystem::path& root) { return root / "data"; }
std::filesystem::path imagesDirOf(const std::filesystem::path& root) { return root / "images"; }
std::filesystem::path attachmentsDirOf(const std::filesystem::path& root) { return root / "attachments"; }
std::filesystem::path databasePathOf(const std::filesystem::path& root) { return dataDirOf(root) / "shiba.db"; }

}  // namespace shiba::core
