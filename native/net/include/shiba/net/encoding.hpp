// Small encoding helpers shared by the clients: the browser's URL encoders,
// base64url, SHA-256 (for PKCE) and random bytes.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace shiba::net {

// encodeURIComponent(): keeps A-Z a-z 0-9 - _ . ! ~ * ' ( ), escapes the rest.
std::string encodeURIComponent(std::string_view s);
// URLSearchParams serialisation (application/x-www-form-urlencoded): keeps
// A-Z a-z 0-9 * - . _, encodes space as '+', escapes the rest.
std::string formEncode(std::string_view s);
// Serialises pairs in order, like `new URLSearchParams(pairs).toString()`.
std::string formEncode(const std::vector<std::pair<std::string, std::string>>& pairs);
// Decodes %XX and '+' (as space), like URLSearchParams.get().
std::string formDecode(std::string_view s);
// Value of one query parameter in a URL or a raw query string, decoded.
// Returns false when it is absent.
bool queryParam(std::string_view urlOrQuery, std::string_view name, std::string& out);

std::string base64Encode(std::string_view bytes);
// base64 with '+/' replaced by '-_' and the '=' padding removed.
std::string base64UrlEncode(std::string_view bytes);

std::array<uint8_t, 32> sha256(std::string_view data);
std::string sha256Bytes(std::string_view data);  // the 32 digest bytes as a string

// Cryptographically random bytes from the OS (std::random_device).
std::string randomBytes(size_t count);

}  // namespace shiba::net
