// Small string helpers that reproduce JavaScript String behaviour used by the
// stores and catalogs (trim(), toLowerCase() for ASCII, the \s class).
#pragma once

#include <string>
#include <string_view>

namespace shiba::core::text {

// Byte length of the JavaScript whitespace code point (\s / String.trim set)
// starting at s[pos], or 0 if there is none.
size_t jsWhitespaceLen(std::string_view s, size_t pos);

// String.prototype.trim(): strips the full JavaScript whitespace set.
std::string jsTrim(std::string_view s);

// toLowerCase() for ASCII letters; other bytes are kept. Every catalog key is
// ASCII, so this matches JavaScript for all lookups the app performs.
std::string asciiLower(std::string_view s);

}  // namespace shiba::core::text
