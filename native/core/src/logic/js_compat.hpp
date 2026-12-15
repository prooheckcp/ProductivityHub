// Private helpers that reproduce small JavaScript behaviours the ports rely on
// (insertion-ordered maps, truthiness of optional strings, ASCII case mapping,
// String.prototype.trim, Math.round, localeCompare).
#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace shiba::core::js {

// Stand-ins for -Infinity / +Infinity in millisecond arithmetic. Only ever used
// on one side of Math.max/Math.min, never subtracted from directly.
inline constexpr int64_t kNegInf = std::numeric_limits<int64_t>::min();
inline constexpr int64_t kPosInf = std::numeric_limits<int64_t>::max();

// JavaScript truthiness of a `string | null` value: null and '' are falsy.
inline bool truthy(const std::optional<std::string>& s) { return s.has_value() && !s->empty(); }

inline std::string asciiLower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

inline std::string asciiUpper(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

inline bool isJsSpace(unsigned char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

inline std::string trim(const std::string& s) {
  size_t b = 0;
  size_t e = s.size();
  while (b < e && isJsSpace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && isJsSpace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

// Math.round: halves round towards +Infinity.
inline double mathRound(double x) { return std::floor(x + 0.5); }

inline void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// A JavaScript Map: keeps first-insertion order, `set` on an existing key
// updates in place.
template <class K, class V>
class OrderedMap {
 public:
  V* get(const K& key) {
    const auto it = index_.find(key);
    return it == index_.end() ? nullptr : &entries_[it->second].second;
  }
  const V* get(const K& key) const {
    const auto it = index_.find(key);
    return it == index_.end() ? nullptr : &entries_[it->second].second;
  }
  V& set(const K& key, V value) {
    const auto it = index_.find(key);
    if (it != index_.end()) {
      entries_[it->second].second = std::move(value);
      return entries_[it->second].second;
    }
    index_.emplace(key, entries_.size());
    entries_.emplace_back(key, std::move(value));
    return entries_.back().second;
  }
  bool has(const K& key) const { return index_.count(key) > 0; }
  size_t size() const { return entries_.size(); }
  std::vector<std::pair<K, V>>& entries() { return entries_; }
  const std::vector<std::pair<K, V>>& entries() const { return entries_; }

 private:
  std::unordered_map<K, size_t> index_;
  std::vector<std::pair<K, V>> entries_;
};

// String.prototype.localeCompare under ICU's root collation (what Node and
// Chromium use for an en-US locale), exact for printable ASCII: punctuation <
// digits < letters, case ignored at the primary level, then lowercase before
// uppercase. Other bytes sort after ASCII by value (an approximation).
int localeCompare(const std::string& a, const std::string& b);

}  // namespace shiba::core::js
