#include "infra/text_util.hpp"

namespace shiba::core::text {

size_t jsWhitespaceLen(std::string_view s, size_t pos) {
  if (pos >= s.size()) return 0;
  const auto c = static_cast<unsigned char>(s[pos]);
  if (c == ' ' || (c >= 0x09 && c <= 0x0D)) return 1;
  auto at = [&](size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
  if (c == 0xC2 && at(pos + 1) == 0xA0) return 2;  // U+00A0
  if (c == 0xE1 && at(pos + 1) == 0x9A && at(pos + 2) == 0x80) return 3;  // U+1680
  if (c == 0xE2 && at(pos + 1) == 0x80) {
    const unsigned d = at(pos + 2);
    if ((d >= 0x80 && d <= 0x8A) || d == 0xA8 || d == 0xA9 || d == 0xAF) return 3;  // U+2000-200A, 2028, 2029, 202F
  }
  if (c == 0xE2 && at(pos + 1) == 0x81 && at(pos + 2) == 0x9F) return 3;  // U+205F
  if (c == 0xE3 && at(pos + 1) == 0x80 && at(pos + 2) == 0x80) return 3;  // U+3000
  if (c == 0xEF && at(pos + 1) == 0xBB && at(pos + 2) == 0xBF) return 3;  // U+FEFF
  return 0;
}

std::string jsTrim(std::string_view s) {
  size_t begin = 0;
  while (begin < s.size()) {
    const size_t n = jsWhitespaceLen(s, begin);
    if (n == 0) break;
    begin += n;
  }
  // Walk forward remembering the end of the last non-whitespace code point, so
  // multi-byte whitespace at the end is recognised correctly.
  size_t end = begin;
  size_t i = begin;
  while (i < s.size()) {
    const size_t n = jsWhitespaceLen(s, i);
    if (n > 0) {
      i += n;
    } else {
      ++i;
      while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
      end = i;
    }
  }
  return std::string(s.substr(begin, end - begin));
}

std::string asciiLower(std::string_view s) {
  std::string out(s);
  for (char& ch : out) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return out;
}

}  // namespace shiba::core::text
