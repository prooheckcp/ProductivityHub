#include <algorithm>

#include <nlohmann/json.hpp>

#include "logic/js_compat.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/logic/app_tracker.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/logic/code_tracker.hpp"

namespace shiba::core {

// ---- appTracker.ts -------------------------------------------------------------

std::string normalizeActiveAppName(const std::string& rawName) {
  if (rawName.size() >= 4 && js::asciiLower(rawName.substr(rawName.size() - 4)) == ".app") {
    return rawName.substr(0, rawName.size() - 4);
  }
  return rawName;
}

AppTracker::AppTracker(SessionSink sink, IdGenerator ids) : sink_(std::move(sink)), ids_(std::move(ids)) {
  if (!ids_) ids_ = [] { return newId(); };
}

void AppTracker::finalizeCurrentSession(TimeMs now) {
  if (!current_ || !currentStart_) return;
  const int64_t durationMs = now - *currentStart_;
  if (durationMs >= kAppTrackerMinDurationMs) {
    AppUsageSession s;
    s.id = ids_();
    s.appName = current_->name;
    s.appPath = current_->path;
    s.startedAt = *currentStart_;
    s.endedAt = now;
    s.durationMs = durationMs;
    if (sink_) sink_(s);
  }
  current_.reset();
  currentStart_.reset();
}

void AppTracker::poll(const Opt<ActiveApp>& active, TimeMs now) {
  if (!active) {
    finalizeCurrentSession(now);
    return;
  }
  if (!current_ || active->name != current_->name) {
    finalizeCurrentSession(now);
    current_ = active;
    currentStart_ = now;
  } else if (currentStart_ && now - *currentStart_ >= kAppTrackerCheckpointMs) {
    const ActiveApp stillActive = *current_;
    finalizeCurrentSession(now);
    current_ = stillActive;
    currentStart_ = now;
  }
}

void AppTracker::onTick(TimeMs now) {
  if (!current_) return;
  const Opt<ActiveApp> same = current_;  // copy: poll() reassigns current_
  poll(same, now);
}

Opt<LiveAppUsage> AppTracker::currentAppUsage() const {
  if (!current_ || !currentStart_) return std::nullopt;
  return LiveAppUsage{current_->name, current_->path, *currentStart_};
}

// ---- codeTracker.ts ------------------------------------------------------------

HeartbeatParseResult parseHeartbeatBody(const std::string& body) {
  HeartbeatParseResult result;
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(body);
  } catch (const std::exception& e) {
    result.error = std::string("SyntaxError: ") + e.what();
    return result;
  }
  auto str = [&](const char* key) -> Opt<std::string> {
    if (!j.is_object()) return std::nullopt;
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return std::nullopt;
    return it->get<std::string>();
  };
  const Opt<std::string> filePath = str("filePath");
  const Opt<std::string> language = str("language");
  if (!js::truthy(filePath) || !js::truthy(language)) {
    result.error = "Missing filePath/language";
    return result;
  }
  HeartbeatPayload p;
  p.filePath = *filePath;
  p.language = *language;
  const Opt<std::string> fileName = str("fileName");
  if (js::truthy(fileName)) {
    p.fileName = *fileName;
  } else {
    const size_t slash = p.filePath.find_last_of("\\/");
    const std::string base = slash == std::string::npos ? p.filePath : p.filePath.substr(slash + 1);
    p.fileName = base.empty() ? p.filePath : base;
  }
  p.projectName = str("projectName");
  result.ok = true;
  result.payload = std::move(p);
  return result;
}

CodeTracker::CodeTracker(SessionSink sink, IdGenerator ids) : sink_(std::move(sink)), ids_(std::move(ids)) {
  if (!ids_) ids_ = [] { return newId(); };
}

void CodeTracker::finalizeCurrent(TimeMs endedAt) {
  if (!current_) return;
  const int64_t durationMs = endedAt - current_->startedAt;
  if (durationMs >= 1000) {
    CodingSession s;
    s.id = ids_();
    s.filePath = current_->filePath;
    s.fileName = current_->fileName;
    s.projectName = current_->projectName;
    s.language = current_->language;
    s.startedAt = current_->startedAt;
    s.endedAt = endedAt;
    s.durationMs = durationMs;
    if (sink_) sink_(s);
  }
  current_.reset();
  lastHeartbeatAt_.reset();
}

void CodeTracker::onHeartbeat(const HeartbeatPayload& rawPayload, TimeMs now) {
  // Resolve the display language from the file extension rather than
  // trusting the editor's languageId verbatim — obscure/newer languages
  // (e.g. Luau) often come through as 'plaintext' otherwise.
  HeartbeatPayload payload = rawPayload;
  payload.language = languageForFile(rawPayload.fileName, rawPayload.language);

  if (current_ && lastHeartbeatAt_) {
    const int64_t gap = now - *lastHeartbeatAt_;
    const bool sameFile = current_->filePath == payload.filePath;
    if (gap > kCodeIdleTimeoutMs) {
      // Genuinely away — close out crediting nothing for the idle gap itself.
      finalizeCurrent(*lastHeartbeatAt_);
    } else if (!sameFile || gap > kMaxHeartbeatGapMs || now - current_->startedAt >= kCodeCheckpointMs) {
      // Whatever the reason for finalizing (file switch, an oversized gap, or
      // a routine durability checkpoint), never credit more than
      // kMaxHeartbeatGapMs past the last heartbeat we actually saw.
      finalizeCurrent(std::min(now, *lastHeartbeatAt_ + kMaxHeartbeatGapMs));
    }
  }

  if (!current_) {
    current_ = LiveCodingSession{payload.filePath, payload.fileName, payload.projectName, payload.language, now};
  } else {
    current_->language = payload.language;
    current_->projectName = payload.projectName;
    current_->fileName = payload.fileName;
  }
  lastHeartbeatAt_ = now;
}

void CodeTracker::onSweep(TimeMs now) {
  if (current_ && lastHeartbeatAt_ && now - *lastHeartbeatAt_ > kCodeIdleTimeoutMs) {
    finalizeCurrent(*lastHeartbeatAt_);
  }
}

void CodeTracker::stop(TimeMs now) { finalizeCurrent(lastHeartbeatAt_.value_or(now)); }

void CodeTracker::reset() {
  current_.reset();
  lastHeartbeatAt_.reset();
}

Opt<LiveCodingSession> CodeTracker::currentCodingSession() const { return current_; }

CodeTrackerStatus CodeTracker::status(int port) const {
  CodeTrackerStatus s;
  s.port = port;
  if (current_) s.current = CodeTrackerCurrent{current_->fileName, current_->language, current_->startedAt};
  s.lastHeartbeatAt = lastHeartbeatAt_;
  return s;
}

int64_t CodeTracker::last24hCodingMs(const std::vector<CodingSession>& stored, TimeMs now) const {
  const TimeMs windowStart = now - kLast24hMs;
  int64_t total = 0;
  for (const CodingSession& session : stored) {
    const TimeMs start = std::max(session.startedAt, windowStart);
    const TimeMs end = std::min(session.endedAt, now);
    if (end > start) total += end - start;
  }
  if (current_) {
    const TimeMs start = std::max(current_->startedAt, windowStart);
    if (now > start) total += now - start;
  }
  return total;
}

}  // namespace shiba::core
