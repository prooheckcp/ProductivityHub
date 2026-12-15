// Shared helpers for the core-data tests (scratch folders, test databases,
// event capture). Header only.
#pragma once

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/database.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::test {

// A unique folder under the system temp dir, removed on destruction.
struct ScratchDir {
  std::filesystem::path path;
  explicit ScratchDir(const std::string& name) {
    path = std::filesystem::temp_directory_path() / ("shiba-core-data-" + name + "-" + core::newId());
    std::filesystem::create_directories(path);
  }
  ~ScratchDir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
};

inline std::shared_ptr<core::Database> openTestDb(const std::filesystem::path& dir, bool publish = true) {
  core::Database::Options o;
  o.publishEvents = publish;
  std::string err;
  auto db = core::Database::open(dir / "shiba.db", o, &err);
  return db;
}

inline void writeText(const std::filesystem::path& p, const std::string& text) {
  std::filesystem::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary);
  out << text;
}

inline std::string readText(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Records every publish of a topic while alive.
struct EventCapture {
  std::vector<nlohmann::json> payloads;
  core::EventBus::SubscriptionId id;
  explicit EventCapture(const std::string& topic) {
    id = core::EventBus::instance().subscribe(topic, [this](const nlohmann::json& p) { payloads.push_back(p); });
  }
  ~EventCapture() { core::EventBus::instance().unsubscribe(id); }
  size_t count() const { return payloads.size(); }
};

// Pins Date.now() for the test's lifetime.
struct FixedNow {
  explicit FixedNow(core::TimeMs t) { core::setNowForTesting(t); }
  void set(core::TimeMs t) { core::setNowForTesting(t); }
  ~FixedNow() { core::setNowForTesting(0); }
};

}  // namespace shiba::test
