#include <shiba/platform/secrets.hpp>

#include <windows.h>
#include <wincred.h>

#include <algorithm>
#include <vector>

#include "win/win_util.hpp"

namespace shiba::platform {

namespace {

// CRED_MAX_CREDENTIAL_BLOB_SIZE (5 * 512). A Supabase session can be larger,
// so long values are split across numbered credentials.
constexpr size_t kChunk = 5 * 512;
const std::wstring kCountPrefix = L"chunks:";

std::wstring targetName(std::string_view service, std::string_view key, size_t index) {
  std::wstring t = detail::widen(service) + L"/" + detail::widen(key);
  if (index > 0) t += L"#" + std::to_wstring(index + 1);
  return t;
}

bool writeOne(const std::wstring& target, const std::wstring& user, std::string_view chunk) {
  CREDENTIALW cred{};
  cred.Type = CRED_TYPE_GENERIC;
  cred.TargetName = const_cast<LPWSTR>(target.c_str());
  cred.CredentialBlobSize = static_cast<DWORD>(chunk.size());
  cred.CredentialBlob = chunk.empty() ? nullptr : reinterpret_cast<LPBYTE>(const_cast<char*>(chunk.data()));
  cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
  cred.UserName = const_cast<LPWSTR>(user.c_str());
  return CredWriteW(&cred, 0) != FALSE;
}

struct Read {
  std::string blob;
  std::wstring user;
};

std::optional<Read> readOne(const std::wstring& target) {
  PCREDENTIALW cred = nullptr;
  if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) return std::nullopt;
  Read r;
  if (cred->CredentialBlob && cred->CredentialBlobSize)
    r.blob.assign(reinterpret_cast<const char*>(cred->CredentialBlob), cred->CredentialBlobSize);
  if (cred->UserName) r.user = cred->UserName;
  CredFree(cred);
  return r;
}

size_t chunkCount(const std::wstring& user) {
  if (user.rfind(kCountPrefix, 0) != 0) return 1;
  try {
    size_t n = std::stoul(user.substr(kCountPrefix.size()));
    return n == 0 ? 1 : n;
  } catch (...) {
    return 1;
  }
}

// Deletes extra chunks from index `from` on, until one is missing.
void deleteChunksFrom(std::string_view key, std::string_view service, size_t from) {
  for (size_t i = from;; ++i) {
    if (!CredDeleteW(targetName(service, key, i).c_str(), CRED_TYPE_GENERIC, 0)) break;
  }
}

}  // namespace

bool setSecret(std::string_view key, std::string_view value, std::string_view service) {
  const size_t count = std::max<size_t>(1, (value.size() + kChunk - 1) / kChunk);
  // Later chunks first, so a reader never sees a count with chunks missing.
  for (size_t i = count; i-- > 1;) {
    if (!writeOne(targetName(service, key, i), L"", value.substr(i * kChunk, kChunk))) return false;
  }
  if (!writeOne(targetName(service, key, 0), kCountPrefix + std::to_wstring(count), value.substr(0, kChunk)))
    return false;
  deleteChunksFrom(key, service, count);
  return true;
}

std::optional<std::string> getSecret(std::string_view key, std::string_view service) {
  auto first = readOne(targetName(service, key, 0));
  if (!first) return std::nullopt;
  std::string value = std::move(first->blob);
  const size_t count = chunkCount(first->user);
  for (size_t i = 1; i < count; ++i) {
    auto part = readOne(targetName(service, key, i));
    if (!part) return std::nullopt;
    value += part->blob;
  }
  return value;
}

bool deleteSecret(std::string_view key, std::string_view service) {
  if (!CredDeleteW(targetName(service, key, 0).c_str(), CRED_TYPE_GENERIC, 0) && GetLastError() != ERROR_NOT_FOUND)
    return false;
  deleteChunksFrom(key, service, 1);
  return true;
}

bool secretsAvailable() { return true; }

}  // namespace shiba::platform
