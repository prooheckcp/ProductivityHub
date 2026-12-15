#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "shiba/net/interfaces.hpp"

namespace shiba::net {

JsonFileKeyValueStore::JsonFileKeyValueStore(std::string path) : path_(std::move(path)) {}

void JsonFileKeyValueStore::load() {
  if (loaded_) return;
  loaded_ = true;
  std::ifstream in(path_, std::ios::binary);
  if (!in) return;
  std::stringstream ss;
  ss << in.rdbuf();
  auto parsed = nlohmann::json::parse(ss.str(), nullptr, false);
  if (!parsed.is_object()) return;
  for (auto it = parsed.begin(); it != parsed.end(); ++it)
    if (it.value().is_string()) items_[it.key()] = it.value().get<std::string>();
}

void JsonFileKeyValueStore::save() {
  nlohmann::json j = nlohmann::json::object();
  for (const auto& [k, v] : items_) j[k] = v;
  std::error_code ec;
  std::filesystem::path p(path_);
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::string tmp = path_ + ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << j.dump(2);
    if (!out) return;
  }
  std::filesystem::rename(tmp, path_, ec);
}

std::optional<std::string> JsonFileKeyValueStore::getItem(const std::string& key) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  auto it = items_.find(key);
  if (it == items_.end()) return std::nullopt;
  return it->second;
}

void JsonFileKeyValueStore::setItem(const std::string& key, const std::string& value) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  items_[key] = value;
  save();
}

void JsonFileKeyValueStore::removeItem(const std::string& key) {
  std::lock_guard<std::mutex> lock(mutex_);
  load();
  if (items_.erase(key)) save();
}

}  // namespace shiba::net
