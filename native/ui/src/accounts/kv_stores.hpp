// The net::KeyValueStore implementations the accounts module injects.
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "shiba/net/interfaces.hpp"

namespace shiba::ui::accounts {

// A JSON object file readable by the owner only (0600 on POSIX), rewritten
// atomically on each change. Holds the Supabase session: the Electron app kept
// it unencrypted in renderer localStorage, so this matches it without the
// Keychain prompts an unsigned development build would trigger on every
// rebuild.
class PrivateFileKeyValueStore : public net::KeyValueStore {
 public:
  explicit PrivateFileKeyValueStore(std::filesystem::path path);
  std::optional<std::string> getItem(const std::string& key) override;
  void setItem(const std::string& key, const std::string& value) override;
  void removeItem(const std::string& key) override;

 private:
  void load();
  void save();
  std::filesystem::path path_;
  std::mutex mutex_;
  bool loaded_ = false;
  std::map<std::string, std::string> items_;
};

// The OS secret store (platform::setSecret), with every key prefixed by a scope
// evaluated on each call ("guest:" or "<userId>:"), so Google tokens and the
// pending WakaTime key stay per identity as the Electron app's
// <identity>/data/*.bin files were. Falls back to memory when no secret store
// is reachable (TS: safeStorage unavailable -> nothing persisted).
class ScopedSecretStore : public net::SecretStore {
 public:
  ScopedSecretStore(std::string service, std::function<std::string()> scope);
  std::optional<std::string> getItem(const std::string& key) override;
  void setItem(const std::string& key, const std::string& value) override;
  void removeItem(const std::string& key) override;

 private:
  std::string fullKey(const std::string& key) const;
  std::string service_;
  std::function<std::string()> scope_;
  bool available_;
  net::MemoryKeyValueStore fallback_;
};

// One shared JsonFileKeyValueStore per file (two instances on one file would
// overwrite each other's keys): <identityRoot>/sync-state.json.
std::shared_ptr<net::KeyValueStore> syncStateStoreFor(const std::filesystem::path& identityRoot);

}  // namespace shiba::ui::accounts
