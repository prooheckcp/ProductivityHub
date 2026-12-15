// WakaTime history import: the edge-function client from
// src/renderer/src/wakatime/importClient.ts plus the API-key handling from
// src/main/wakatimeImport.ts. Every WakaTime request happens inside the
// `wakatime-import` edge function; this client only sends the user's key and
// receives the aggregated result. The store-side parts of wakatimeImport.ts
// (saving imported days, the import state, firstTrackedDate) belong to core.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/net/interfaces.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::net {

struct WakaTimeImportStatusResponse {
  bool imported = false;
  std::optional<shiba::WakaTimeImportSummary> summary;
};

struct WakaTimeFinishResponse {
  std::vector<shiba::ImportedCodingDay> days;
  shiba::WakaTimeImportSummary summary;
};

template <class T>
struct WakaTimeResult {
  std::optional<T> value;
  std::optional<std::string> error;  // WakaTimeImportError message ("paused" when stopped)
};

using WakaTimeProgress = std::function<void(const std::optional<std::string>& dumpId, double percent)>;

struct WakaTimeOptions {
  Sleeper sleep;                   // default: real sleep
  int64_t pollIntervalMs = 5000;   // POLL_INTERVAL_MS
};

class WakaTimeImportClient {
 public:
  WakaTimeImportClient(std::shared_ptr<SupabaseClient> client, std::shared_ptr<SecretStore> secrets,
                       WakaTimeOptions options = {});

  WakaTimeResult<WakaTimeImportStatusResponse> fetchImportStatus();
  // start -> poll every 5 s until ready -> finish.
  WakaTimeResult<WakaTimeFinishResponse> runImport(const std::string& apiKey, const std::string& firstTrackedDate,
                                                   const WakaTimeProgress& onProgress,
                                                   const std::function<bool()>& shouldContinue);
  // Resumes polling a dump requested in an earlier app session.
  WakaTimeResult<WakaTimeFinishResponse> resumeImport(const std::string& apiKey, const std::string& firstTrackedDate,
                                                      const std::optional<std::string>& dumpId,
                                                      const WakaTimeProgress& onProgress,
                                                      const std::function<bool()>& shouldContinue);

  // The key outlives the window for exactly as long as an import is pending
  // (a dump takes minutes to build), then is wiped. Secret store key "wakatime-key".
  void storeKeyForPendingImport(const std::string& apiKey);
  std::optional<std::string> readStoredKey();
  void clearStoredKey();

 private:
  struct Invoked {
    nlohmann::json data;
    std::optional<std::string> error;
  };
  Invoked invoke(const std::string& action, nlohmann::json body);
  void sleep(int64_t ms);

  std::shared_ptr<SupabaseClient> client_;
  std::shared_ptr<SecretStore> secrets_;
  WakaTimeOptions options_;
};

// friendlyMessage(): plain-language text for errors the user can fix.
std::string wakaTimeFriendlyMessage(const std::string& raw);

}  // namespace shiba::net
