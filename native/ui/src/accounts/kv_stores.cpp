#include "kv_stores.hpp"

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "shiba/platform/secrets.hpp"

namespace shiba::ui::accounts {

namespace fs = std::filesystem;

PrivateFileKeyValueStore::PrivateFileKeyValueStore(fs::path path) : path_(std::move(path)) {}

void PrivateFileKeyValueStore::load() {
  if (loaded_) return;
  loaded_ = true;
  std::ifstream in(path_, std::ios::binary);
  if (!in) return;
  std::stringstream ss;
  ss << in.rdbuf();
  auto j = nlohmann::json::parse(ss.str(), nullptr, false);
  if (!j.is_object()) return;
  for (auto it = j.begin(); it != j.end(); ++it)
    if (it.value().is_string()) items_[it.key()] = it.value().get<std::string>();
}

void PrivateFileKeyValueStore::save() {
  nlohmann::json j = nlohmann::json::object();
  for (const auto& [k, v] : items_) j[k] = v;
  std::error_code ec;
  if (path_.has_parent_path()) fs::create_directories(path_.parent_path(), ec);
  const fs::path tmp = path_.string() + ".tmp";
  {
    // Create empty, restrict, then write: the token never sits in a readable file.
    std::ofstream create(tmp, std::ios::binary | std::ios::trunc);
    if (!create) return;
  }
  fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << j.dump(2);
    if (!out) return;
  }
  fs::rename(tmp, path_, ec);
}

std::optional<std::string> PrivateFileKeyValueStore::getItem(const std::string& key) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  auto it = items_.find(key);
  if (it == items_.end()) return std::nullopt;
  return it->second;
}

void PrivateFileKeyValueStore::setItem(const std::string& key, const std::string& value) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  items_[key] = value;
  save();
}

void PrivateFileKeyValueStore::removeItem(const std::string& key) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  if (items_.erase(key) > 0) save();
}

// ---- ScopedSecretStore ----

ScopedSecretStore::ScopedSecretStore(std::string service, std::function<std::string()> scope)
    : service_(std::move(service)), scope_(std::move(scope)), available_(platform::secretsAvailable()) {}

std::string ScopedSecretStore::fullKey(const std::string& key) const {
  return (scope_ ? scope_() : std::string("guest")) + ":" + key;
}

std::optional<std::string> ScopedSecretStore::getItem(const std::string& key) {
  if (!available_) return fallback_.getItem(fullKey(key));
  return platform::getSecret(fullKey(key), service_);
}

void ScopedSecretStore::setItem(const std::string& key, const std::string& value) {
  if (!available_ || !platform::setSecret(fullKey(key), value, service_)) fallback_.setItem(fullKey(key), value);
}

void ScopedSecretStore::removeItem(const std::string& key) {
  fallback_.removeItem(fullKey(key));
  if (available_) platform::deleteSecret(fullKey(key), service_);
}

// ---- sync-state.json registry ----

std::shared_ptr<net::KeyValueStore> syncStateStoreFor(const fs::path& identityRoot) {
  static std::mutex mutex;
  static std::map<std::string, std::shared_ptr<net::KeyValueStore>> stores;
  const std::string path = (identityRoot / "sync-state.json").string();
  std::lock_guard<std::mutex> lock(mutex);
  auto& slot = stores[path];
  if (!slot) slot = std::make_shared<net::JsonFileKeyValueStore>(path);
  return slot;
}

}  // namespace shiba::ui::accounts
