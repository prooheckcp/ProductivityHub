// Export / import of a whole identity (src/main/dataTransfer.ts). The bundle is
// also the cloud backup payload (Supabase user_data.bundle).
//
// serializeBundle() produces what JSON.stringify(buildBundle(), null, 2) writes
// in the Electron app: same keys, same key order, two-space indent, integers
// without ".0", nullable fields as null. A file exported by either app imports
// into the other.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// The full snapshot of an identity's local data, read under one lock.
DataBundle buildBundle(Database& db);

nlohmann::ordered_json bundleToJson(const DataBundle& bundle);
std::string serializeBundle(const DataBundle& bundle);

// Partial<DataBundle>: each field is set only when the key was present (and
// not null) in the JSON.
struct PartialDataBundle {
  std::optional<TimeMs> exportedAt;
  std::optional<AppSettings> settings;
  std::optional<std::vector<Timer>> timers;
  std::optional<std::vector<TimerSession>> timerSessions;
  std::optional<std::vector<AppUsageSession>> appUsageSessions;
  std::optional<std::vector<Project>> projects;
  std::optional<std::vector<Category>> categories;
  std::optional<std::vector<Task>> tasks;
  std::optional<AchievementProgress> achievements;
  std::optional<std::vector<Alarm>> alarms;
  std::optional<std::vector<CountdownTimer>> countdownTimers;
  std::optional<std::vector<CodingSession>> codingSessions;
  std::optional<std::vector<ImportedCodingDay>> importedCodingDays;
  std::optional<std::vector<Note>> notes;
  std::optional<std::vector<NoteGroup>> noteGroups;
  std::optional<std::vector<NoteFile>> noteFiles;
  std::optional<std::vector<CalendarCollection>> calendars;
  std::optional<std::vector<CalendarEvent>> calendarEvents;
};

PartialDataBundle partialBundleFromJson(const nlohmann::json& j);
PartialDataBundle toPartial(const DataBundle& bundle);
std::optional<PartialDataBundle> parseBundle(const std::string& text, std::string* error = nullptr);

struct RestoreOptions {
  // Cloud sync keeps machine-only settings (launchAtLogin, showTimerOverlay)
  // and merges the synced theme fields separately.
  bool skipSettings = false;
};

// restoreBundle: writes a bundle into the identity's stores in one transaction.
// Timers, timer sessions, app usage and to-do data are always replaced (empty
// when missing); the rest only when present. Google calendar rows are dropped.
bool restoreBundle(Database& db, const PartialDataBundle& bundle, const RestoreOptions& options = {},
                   std::string* error = nullptr);

// The IPC 'data:restoreBundle' handler used by cloud restore and guest-data
// adoption: back up first, restore with skipSettings, then apply the synced
// settings fields (backgroundGradient, font, textColor, language).
bool restoreSyncedBundle(Database& db, const std::filesystem::path& identityRoot, const PartialDataBundle& bundle,
                         std::string* error = nullptr);

// exportData / importData without the dialogs (the caller picks the path).
std::string defaultExportFileName(TimeMs now);  // shiba-tracker-export-YYYY-MM-DD.json (UTC date)
bool exportDataToFile(Database& db, const std::filesystem::path& file, std::string* error = nullptr);
bool importDataFromFile(Database& db, const std::filesystem::path& file, std::string* error = nullptr);

// Snapshot of the identity's database into <identityRoot>/backups/<stamp>_<reason>/shiba.db
// before anything overwrites it; keeps the 10 newest backups.
bool backupCurrentData(Database& db, const std::filesystem::path& identityRoot, const std::string& reason,
                       std::string* error = nullptr);

}  // namespace shiba::core
