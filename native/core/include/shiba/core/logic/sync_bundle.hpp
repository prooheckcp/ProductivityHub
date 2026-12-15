// Port of src/shared/syncBundle.ts plus the pure helpers of
// src/renderer/src/sync/syncEngine.ts (bundleHasData).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::core {

// Settings that live only on this machine and must never sync to the cloud.
// Everything else in AppSettings (the theme fields) does sync.
inline constexpr std::array<const char*, 4> kMachineOnlySettingKeys = {"launchAtLogin", "showTimerOverlay", "overlayCorner",
                                                                      "overlayDisplay"};

// The subset of settings that syncs across devices (theme + language). Language
// belongs here rather than in machine-only: it's a fact about the person, not
// the computer.
struct SyncedSettings {
  std::string backgroundGradient;
  FontChoice font = FontChoice::System;
  Opt<std::string> textColor;
  Opt<std::string> language;
};

inline SyncedSettings pickSyncedSettings(const AppSettings& settings) {
  return {settings.backgroundGradient, settings.font, settings.textColor, settings.language};
}

// Total tracked time across every source, used as the anti-cheat aggregate the
// server validates. Summing completed sessions keeps it monotonic (it only ever
// grows), so an implausible jump is easy to detect.
inline int64_t computeTotalTrackedMs(const std::vector<TimerSession>& timerSessions,
                                     const std::vector<AppUsageSession>& appUsageSessions,
                                     const std::vector<CodingSession>& codingSessions) {
  int64_t total = 0;
  for (const auto& s : timerSessions) total += s.durationMs;
  for (const auto& s : appUsageSessions) total += s.durationMs;
  for (const auto& s : codingSessions) total += s.durationMs;
  return total;
}

inline int64_t computeTotalTrackedMs(const DataBundle& bundle) {
  return computeTotalTrackedMs(bundle.timerSessions, bundle.appUsageSessions, bundle.codingSessions);
}

// True when a bundle actually contains user content worth uploading (used to
// decide whether to offer the "upload local data?" prompt on first login).
inline bool bundleHasData(const DataBundle& b) {
  return !b.timers.empty() || !b.timerSessions.empty() || !b.tasks.empty() || !b.projects.empty() ||
         !b.notes.empty() || !b.appUsageSessions.empty() || !b.codingSessions.empty() || !b.alarms.empty() ||
         !b.countdownTimers.empty();
}

}  // namespace shiba::core
