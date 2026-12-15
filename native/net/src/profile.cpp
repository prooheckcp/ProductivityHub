#include "shiba/net/profile.hpp"

#include <cctype>

#include "shiba/core/time_util.hpp"

namespace shiba::net {

namespace {

std::optional<std::string> optStr(const nlohmann::json& row, const char* key) {
  auto it = row.find(key);
  if (it == row.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

nlohmann::json nullable(const std::optional<std::string>& v) { return v ? nlohmann::json(*v) : nlohmann::json(nullptr); }

ProfileResult upsertProfile(SupabaseClient& client, nlohmann::json row) {
  RestResult r = client.upsert("profiles", row, "id");
  if (!r.error) return {};
  ProfileResult out;
  out.errorCode = r.error->code;
  out.error = r.error->message.empty() ? r.error->details : r.error->message;
  if (out.error->empty()) out.error = "request failed";
  return out;
}

}  // namespace

shiba::Profile fetchProfile(SupabaseClient& client, const std::string& userId) {
  shiba::Profile p;
  p.id = userId;
  RestResult r = client.select("profiles", "id, username, avatar_url, country, onboarded_at", {{"id", userId}}, true);
  if (r.error || !r.data.is_object()) return p;
  p.id = optStr(r.data, "id").value_or(userId);
  p.username = optStr(r.data, "username");
  p.avatarUrl = optStr(r.data, "avatar_url");
  p.country = optStr(r.data, "country");
  p.onboardedAt = optStr(r.data, "onboarded_at");
  return p;
}

ProfileResult updateUsername(SupabaseClient& client, const std::string& userId, const std::string& username, int64_t nowMs) {
  std::string trimmed = username;
  while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
  size_t start = 0;
  while (start < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[start]))) ++start;
  trimmed = trimmed.substr(start);
  if (trimmed.empty()) return {std::string("Username cannot be empty."), ""};
  ProfileResult r = upsertProfile(client, {{"id", userId}, {"username", trimmed}, {"updated_at", core::toIsoString(nowMs)}});
  if (r.error && r.errorCode == "23505") r.error = "That username is already taken.";
  return r;
}

ProfileResult updateCountry(SupabaseClient& client, const std::string& userId, const std::optional<std::string>& country,
                            int64_t nowMs) {
  return upsertProfile(client, {{"id", userId}, {"country", nullable(country)}, {"updated_at", core::toIsoString(nowMs)}});
}

ProfileResult setAvatarValue(SupabaseClient& client, const std::string& userId, const std::string& value, int64_t nowMs) {
  return upsertProfile(client, {{"id", userId}, {"avatar_url", value}, {"updated_at", core::toIsoString(nowMs)}});
}

ProfileResult completeOnboarding(SupabaseClient& client, const std::string& userId, const std::string& username,
                                 const std::optional<std::string>& avatarUrl, const std::optional<std::string>& country,
                                 int64_t nowMs) {
  std::string trimmed = username;
  while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
  size_t start = 0;
  while (start < trimmed.size() && std::isspace(static_cast<unsigned char>(trimmed[start]))) ++start;
  trimmed = trimmed.substr(start);
  if (trimmed.empty()) return {std::string("empty"), ""};
  const std::string at = core::toIsoString(nowMs);
  ProfileResult r = upsertProfile(client, {{"id", userId},
                                           {"username", trimmed},
                                           {"avatar_url", nullable(avatarUrl)},
                                           {"country", nullable(country)},
                                           {"onboarded_at", at},
                                           {"updated_at", at}});
  // 23505 = unique_violation: the username was taken after the availability check.
  if (r.error && r.errorCode == "23505") r.error = "taken";
  return r;
}

AvatarUploadResult uploadAvatar(SupabaseClient& client, const std::string& userId, const std::string& bytes,
                                const std::string& contentType, int64_t nowMs) {
  // Fixed path per user (upsert) so files never accumulate; the cache-busting
  // query on the stored URL forces the new image to show.
  const std::string path = userId + "/avatar";
  StorageResult up = client.uploadObject("avatars", path, bytes, contentType, true);
  if (up.error) return {up.error, std::nullopt};
  std::string url = client.publicUrl("avatars", path) + "?t=" + std::to_string(nowMs);
  ProfileResult r = setAvatarValue(client, userId, url, nowMs);
  if (r.error) return {r.error, std::nullopt};
  return {std::nullopt, url};
}

std::optional<std::string> fetchCountryByIp(HttpClient& http, const std::string& url) {
  HttpRequest req(HttpMethod::Get, url);
  req.timeoutMs = 10000;
  HttpResponse res = http.send(req);
  if (!res.ok()) return std::nullopt;
  auto j = res.json();
  if (!j) return std::nullopt;
  auto code = optStr(*j, "country");
  if (!code) return std::nullopt;
  for (char& c : *code) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return code;
}

}  // namespace shiba::net
