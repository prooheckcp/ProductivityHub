#include "shiba/net/wakatime.hpp"

#include <cctype>
#include <chrono>
#include <thread>

namespace shiba::net {

namespace {

constexpr const char* kFunctionName = "wakatime-import";
constexpr const char* kKeyName = "wakatime-key";

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

int64_t toInt(const nlohmann::json& j, const char* key) {
  if (!j.is_object() || !j.contains(key)) return 0;
  const auto& v = j[key];
  if (v.is_number_integer()) return v.get<int64_t>();
  if (v.is_number()) return static_cast<int64_t>(v.get<double>());
  return 0;
}

double toDouble(const nlohmann::json& j, const char* key) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_number()) return 0;
  return j[key].get<double>();
}

std::string toStr(const nlohmann::json& j, const char* key) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_string()) return {};
  return j[key].get<std::string>();
}

shiba::WakaTimeImportSummary parseSummary(const nlohmann::json& j) {
  shiba::WakaTimeImportSummary s;
  s.days = static_cast<int>(toInt(j, "days"));
  s.totalMs = toInt(j, "totalMs");
  s.skippedMs = toInt(j, "skippedMs");
  s.cutoffDate = toStr(j, "cutoffDate");
  s.importedAt = toInt(j, "importedAt");
  if (j.is_object() && j.contains("topLanguages") && j["topLanguages"].is_array())
    for (const auto& l : j["topLanguages"]) s.topLanguages.push_back({toStr(l, "language"), toInt(l, "ms")});
  return s;
}

std::optional<std::string> dumpIdOf(const nlohmann::json& j) {
  if (j.is_object() && j.contains("dumpId") && j["dumpId"].is_string()) return j["dumpId"].get<std::string>();
  return std::nullopt;
}

WakaTimeFinishResponse parseFinish(const nlohmann::json& j) {
  WakaTimeFinishResponse f;
  if (j.is_object() && j.contains("days") && j["days"].is_array())
    for (const auto& d : j["days"]) f.days.push_back({toStr(d, "date"), toStr(d, "language"), toInt(d, "ms")});
  if (j.is_object() && j.contains("summary")) f.summary = parseSummary(j["summary"]);
  return f;
}

nlohmann::json dumpIdJson(const std::optional<std::string>& id) { return id ? nlohmann::json(*id) : nlohmann::json(nullptr); }

}  // namespace

std::string wakaTimeFriendlyMessage(const std::string& raw) {
  const std::string text = lower(raw);
  if (text.find("401") != std::string::npos || text.find("unauthorized") != std::string::npos ||
      text.find("invalid api key") != std::string::npos)
    return "That key didn't work. Copy the whole key from wakatime.com/api-key and try again.";
  if (text.find("already imported") != std::string::npos)
    return "Your WakaTime history has already been imported — it can only be done once.";
  // A missing function surfaces as a fetch failure, not a 404.
  if (text.find("failed to send a request") != std::string::npos || text.find("not found") != std::string::npos)
    return "The import service isn’t deployed yet — run \"supabase functions deploy wakatime-import\" (see "
           "docs/wakatime-import-plan.md).";
  if (text.find("failed to fetch") != std::string::npos || text.find("network") != std::string::npos)
    return "Couldn't reach the server. Check your connection and try again.";
  return raw;
}

WakaTimeImportClient::WakaTimeImportClient(std::shared_ptr<SupabaseClient> client, std::shared_ptr<SecretStore> secrets,
                                           WakaTimeOptions options)
    : client_(std::move(client)), secrets_(std::move(secrets)), options_(std::move(options)) {}

void WakaTimeImportClient::sleep(int64_t ms) {
  if (options_.sleep) options_.sleep(ms);
  else std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

WakaTimeImportClient::Invoked WakaTimeImportClient::invoke(const std::string& action, nlohmann::json body) {
  body["action"] = action;
  FunctionResult r = client_->invokeFunction(kFunctionName, body);
  Invoked out;
  if (r.error) {
    // functions-js hides the function's own error body behind a generic
    // message, so read it off the response when there is one.
    std::optional<std::string> detail;
    if (!r.fetchError) {
      auto j = nlohmann::json::parse(r.body, nullptr, false);
      if (j.is_object() && j.contains("error") && j["error"].is_string() && !j["error"].get<std::string>().empty())
        detail = wakaTimeFriendlyMessage(j["error"].get<std::string>());
    }
    out.error = detail ? *detail : wakaTimeFriendlyMessage(*r.error);
    return out;
  }
  if (r.data.is_object() && r.data.contains("error")) {
    const auto& e = r.data["error"];
    out.error = wakaTimeFriendlyMessage(e.is_string() ? e.get<std::string>() : e.dump());
    return out;
  }
  out.data = r.data;
  return out;
}

WakaTimeResult<WakaTimeImportStatusResponse> WakaTimeImportClient::fetchImportStatus() {
  WakaTimeResult<WakaTimeImportStatusResponse> out;
  Invoked r = invoke("status", nlohmann::json::object());
  if (r.error) {
    out.error = r.error;
    return out;
  }
  WakaTimeImportStatusResponse s;
  s.imported = r.data.is_object() && r.data.value("imported", false);
  if (r.data.is_object() && r.data.contains("summary") && r.data["summary"].is_object()) s.summary = parseSummary(r.data["summary"]);
  out.value = s;
  return out;
}

WakaTimeResult<WakaTimeFinishResponse> WakaTimeImportClient::runImport(const std::string& apiKey,
                                                                       const std::string& firstTrackedDate,
                                                                       const WakaTimeProgress& onProgress,
                                                                       const std::function<bool()>& shouldContinue) {
  WakaTimeResult<WakaTimeFinishResponse> out;
  Invoked start = invoke("start", {{"apiKey", apiKey}, {"firstTrackedDate", firstTrackedDate}});
  if (start.error) {
    out.error = start.error;
    return out;
  }
  const auto dumpId = dumpIdOf(start.data);
  double percent = toDouble(start.data, "percent");
  if (onProgress) onProgress(dumpId, percent);

  while (percent < 100) {
    if (shouldContinue && !shouldContinue()) return {std::nullopt, std::string("paused")};
    sleep(options_.pollIntervalMs);
    if (shouldContinue && !shouldContinue()) return {std::nullopt, std::string("paused")};
    Invoked poll = invoke("poll", {{"apiKey", apiKey}, {"dumpId", dumpIdJson(dumpId)}});
    if (poll.error) {
      out.error = poll.error;
      return out;
    }
    percent = toDouble(poll.data, "percent");
    if (onProgress) onProgress(dumpId, percent);
    if (poll.data.is_object() && poll.data.value("ready", false)) break;
  }

  Invoked finish = invoke("finish", {{"apiKey", apiKey}, {"firstTrackedDate", firstTrackedDate}, {"dumpId", dumpIdJson(dumpId)}});
  if (finish.error) {
    out.error = finish.error;
    return out;
  }
  out.value = parseFinish(finish.data);
  return out;
}

WakaTimeResult<WakaTimeFinishResponse> WakaTimeImportClient::resumeImport(const std::string& apiKey,
                                                                          const std::string& firstTrackedDate,
                                                                          const std::optional<std::string>& dumpId,
                                                                          const WakaTimeProgress& onProgress,
                                                                          const std::function<bool()>& shouldContinue) {
  WakaTimeResult<WakaTimeFinishResponse> out;
  bool ready = false;
  while (!ready) {
    if (shouldContinue && !shouldContinue()) return {std::nullopt, std::string("paused")};
    Invoked poll = invoke("poll", {{"apiKey", apiKey}, {"dumpId", dumpIdJson(dumpId)}});
    if (poll.error) {
      out.error = poll.error;
      return out;
    }
    if (onProgress) onProgress(dumpId, toDouble(poll.data, "percent"));
    ready = poll.data.is_object() && poll.data.value("ready", false);
    if (!ready) sleep(options_.pollIntervalMs);
  }
  Invoked finish = invoke("finish", {{"apiKey", apiKey}, {"firstTrackedDate", firstTrackedDate}, {"dumpId", dumpIdJson(dumpId)}});
  if (finish.error) {
    out.error = finish.error;
    return out;
  }
  out.value = parseFinish(finish.data);
  return out;
}

void WakaTimeImportClient::storeKeyForPendingImport(const std::string& apiKey) {
  if (secrets_) secrets_->setItem(kKeyName, apiKey);
}

std::optional<std::string> WakaTimeImportClient::readStoredKey() {
  if (!secrets_) return std::nullopt;
  return secrets_->getItem(kKeyName);
}

void WakaTimeImportClient::clearStoredKey() {
  if (secrets_) secrets_->removeItem(kKeyName);
}

}  // namespace shiba::net
