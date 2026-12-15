// Shared helpers for the golden tests: fixture loading, TZ switching and exact
// JSON comparison against the outputs the TypeScript produced
// (native/scripts/golden/generate.mjs).
#pragma once

#include <doctest/doctest.h>

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/enums.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/models.hpp"

namespace golden {

using json = nlohmann::json;

struct Zone {
  const char* tz;
  const char* dir;
};
inline const std::vector<Zone>& zones() {
  static const std::vector<Zone> kZones = {{"Asia/Tokyo", "Asia_Tokyo"}, {"America/New_York", "America_New_York"}};
  return kZones;
}

// Sets TZ for the lifetime of the object and restores the previous value.
class TzGuard {
 public:
  explicit TzGuard(const char* tz) {
    const char* old = std::getenv("TZ");
    if (old) old_ = old;
    setenv("TZ", tz, 1);
    tzset();
  }
  ~TzGuard() {
    if (old_) {
      setenv("TZ", old_->c_str(), 1);
    } else {
      unsetenv("TZ");
    }
    tzset();
  }
  TzGuard(const TzGuard&) = delete;
  TzGuard& operator=(const TzGuard&) = delete;

 private:
  std::optional<std::string> old_;
};

inline json loadFixture(const std::string& dir, const std::string& name) {
  const std::string path = std::string(SHIBA_TEST_DATA_DIR) + "/golden/fixtures/" + dir + "/" + name + ".json";
  std::ifstream in(path);
  REQUIRE_MESSAGE(in.good(), "missing fixture " << path);
  std::stringstream ss;
  ss << in.rdbuf();
  return json::parse(ss.str());
}

// TypeScript emits `key: null` and `key: undefined` (dropped) for the same
// meaning; C++ may leave unset optionals out. Remove null object members on
// both sides before comparing.
inline json stripNulls(const json& j) {
  if (j.is_object()) {
    json out = json::object();
    for (auto it = j.begin(); it != j.end(); ++it) {
      if (!it.value().is_null()) out[it.key()] = stripNulls(it.value());
    }
    return out;
  }
  if (j.is_array()) {
    json out = json::array();
    for (const auto& v : j) out.push_back(stripNulls(v));
    return out;
  }
  return j;
}

// Exact comparison. Numbers compare by value (nlohmann treats 5 and 5.0 as equal).
struct Counter {
  int compared = 0;
  int failed = 0;
};
inline std::map<std::string, Counter>& counters() {
  static std::map<std::string, Counter> c;
  return c;
}

inline bool same(const std::string& area, const json& expected, const json& actual, const std::string& label) {
  Counter& c = counters()[area];
  ++c.compared;
  const json e = stripNulls(expected);
  const json a = stripNulls(actual);
  if (e == a) return true;
  ++c.failed;
  std::string diff = json::diff(e, a).dump();
  if (diff.size() > 1500) diff = diff.substr(0, 1500) + "...";
  std::string exp = e.dump();
  if (exp.size() > 800) exp = exp.substr(0, 800) + "...";
  FAIL_CHECK(area << " / " << label << "\n  expected: " << exp << "\n  patch to actual: " << diff);
  return false;
}

template <class T>
T parse(const json& j) {
  T v{};
  shiba::from_json(j, v);
  return v;
}

template <class T>
std::vector<T> parseList(const json& j) {
  std::vector<T> out;
  for (const auto& item : j) out.push_back(parse<T>(item));
  return out;
}

template <class T>
json toJson(const T& v) {
  json j;
  shiba::to_json(j, v);
  return j;
}

template <class T>
std::optional<T> optField(const json& j, const char* key) {
  if (!j.contains(key) || j.at(key).is_null()) return std::nullopt;
  return j.at(key).get<T>();
}

}  // namespace golden
