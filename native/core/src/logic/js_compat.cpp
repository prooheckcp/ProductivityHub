#include "logic/js_compat.hpp"

#include <array>
#include <cstring>

namespace shiba::core::js {

namespace {

// Primary order of printable ASCII under ICU root collation (non-ignorable),
// as reported by Node's localeCompare. Letters appear once (case-folded).
constexpr const char* kPrimaryOrder = "\t\n\v\f\r _-,;:!?.'\"()[]{}@*/\\&#%`^+<=>|~$0123456789abcdefghijklmnopqrstuvwxyz";

struct Weights {
  std::array<int, 256> primary{};
  Weights() {
    const size_t n = std::strlen(kPrimaryOrder);
    for (int i = 0; i < 256; ++i) primary[static_cast<size_t>(i)] = 1000 + i;  // unknown: after ASCII, by byte
    for (int i = 0; i < 32; ++i) primary[static_cast<size_t>(i)] = 0;          // other controls: ignorable-ish
    for (size_t i = 0; i < n; ++i) primary[static_cast<unsigned char>(kPrimaryOrder[i])] = static_cast<int>(i + 1);
    for (int c = 'A'; c <= 'Z'; ++c) primary[static_cast<size_t>(c)] = primary[static_cast<size_t>(c - 'A' + 'a')];
  }
};

const Weights& weights() {
  static const Weights w;
  return w;
}

}  // namespace

int localeCompare(const std::string& a, const std::string& b) {
  const Weights& w = weights();
  auto primaries = [&](const std::string& s) {
    std::vector<int> out;
    out.reserve(s.size());
    for (unsigned char c : s) {
      const int p = w.primary[c];
      if (p != 0) out.push_back(p);
    }
    return out;
  };
  const std::vector<int> pa = primaries(a);
  const std::vector<int> pb = primaries(b);
  if (pa != pb) return pa < pb ? -1 : 1;
  // Tertiary: lowercase before uppercase, position by position.
  auto tertiary = [](const std::string& s) {
    std::vector<int> out;
    for (unsigned char c : s) out.push_back(c >= 'A' && c <= 'Z' ? 1 : 0);
    return out;
  };
  const std::vector<int> ta = tertiary(a);
  const std::vector<int> tb = tertiary(b);
  if (ta != tb) return ta < tb ? -1 : 1;
  return 0;
}

}  // namespace shiba::core::js
