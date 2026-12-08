// Interfaces the app injects into net/. Nothing in net/ talks to the OS secret
// store, the file system layout or the browser directly: the app wires these to
// platform/ (Keychain / DPAPI / libsecret, open URL) and to core/ (stores).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace shiba::net {

// A string key-value store with the semantics of `localStorage`. Used for:
//  - the Supabase session (back it with the platform secret store),
//  - Google Calendar tokens and OAuth client credentials (secret store),
//  - the pending WakaTime API key (secret store),
//  - small sync bookkeeping such as `sync:last-backup-at:<userId>` (plain file).
// Implementations must be thread-safe.
class KeyValueStore {
 public:
  virtual ~KeyValueStore() = default;
  virtual std::optional<std::string> getItem(const std::string& key) = 0;
  virtual void setItem(const std::string& key, const std::string& value) = 0;
  virtual void removeItem(const std::string& key) = 0;
};

// Secrets go through the same interface; the alias documents intent at call sites.
using SecretStore = KeyValueStore;

// In-memory store, for tests and as a fallback when no secret store exists.
class MemoryKeyValueStore : public KeyValueStore {
 public:
  std::optional<std::string> getItem(const std::string& key) override {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = items_.find(key);
    if (it == items_.end()) return std::nullopt;
    return it->second;
  }
  void setItem(const std::string& key, const std::string& value) override {
    std::lock_guard<std::mutex> lock(mutex_);
    items_[key] = value;
  }
  void removeItem(const std::string& key) override {
    std::lock_guard<std::mutex> lock(mutex_);
    items_.erase(key);
  }
  std::map<std::string, std::string> snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    return items_;
  }

 private:
  std::mutex mutex_;
  std::map<std::string, std::string> items_;
};

// A JSON object on disk ({"key": "value", ...}), rewritten atomically on every
// change. The replacement for renderer `localStorage` for non-secret values.
class JsonFileKeyValueStore : public KeyValueStore {
 public:
  explicit JsonFileKeyValueStore(std::string path);
  std::optional<std::string> getItem(const std::string& key) override;
  void setItem(const std::string& key, const std::string& value) override;
  void removeItem(const std::string& key) override;

 private:
  void load();
  void save();
  std::string path_;
  std::mutex mutex_;
  bool loaded_ = false;
  std::map<std::string, std::string> items_;
};

// Date.now() in milliseconds. Defaults to core::nowMs when left empty.
using Clock = std::function<int64_t()>;
// Blocks the calling (worker) thread. Tests inject one that advances a fake clock.
using Sleeper = std::function<void(int64_t ms)>;
// Opens a URL in the user's browser (platform::openUrl). Returns false on failure.
using OpenUrl = std::function<bool(const std::string& url)>;

}  // namespace shiba::net
