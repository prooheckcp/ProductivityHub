// The `profiles` row and avatar storage calls from
// src/renderer/src/auth/ProfileContext.tsx. The UI-side decisions (random first
// username, country auto-detect, onboarding) stay in ui/; these are the requests.
#pragma once

#include <optional>
#include <string>

#include "shiba/core/models.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::net {

struct ProfileResult {
  std::optional<std::string> error;
  std::string errorCode;  // PostgREST code, e.g. "23505" (username taken)
};

// load(): the row, or an empty profile for this id when there is none (or on error).
shiba::Profile fetchProfile(SupabaseClient& client, const std::string& userId);

// Each is an upsert on `profiles` (onConflict 'id') with updated_at = now.
ProfileResult updateUsername(SupabaseClient& client, const std::string& userId, const std::string& username,
                             int64_t nowMs);
ProfileResult updateCountry(SupabaseClient& client, const std::string& userId, const std::optional<std::string>& country,
                            int64_t nowMs);
ProfileResult setAvatarValue(SupabaseClient& client, const std::string& userId, const std::string& value, int64_t nowMs);
ProfileResult completeOnboarding(SupabaseClient& client, const std::string& userId, const std::string& username,
                                 const std::optional<std::string>& avatarUrl, const std::optional<std::string>& country,
                                 int64_t nowMs);

struct AvatarUploadResult {
  std::optional<std::string> error;
  std::optional<std::string> url;  // public URL with a ?t=<ms> cache buster
};

// Uploads to avatars/<userId>/avatar (upsert) and stores the public URL.
AvatarUploadResult uploadAvatar(SupabaseClient& client, const std::string& userId, const std::string& bytes,
                                const std::string& contentType, int64_t nowMs);

// shared/countries.ts fetchCountryByIp(): GET https://api.country.is/ -> the
// upper-cased country code, nullopt on any failure. resolveCountry() then falls
// back to the OS locale region (platform/).
std::optional<std::string> fetchCountryByIp(HttpClient& http, const std::string& url = "https://api.country.is/");

}  // namespace shiba::net
