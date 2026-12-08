// One-time import of an identity folder's Electron JSON files into SQLite.
//
// The first time an identity folder is opened with JSON files in <root>/data and
// no shiba.db, every file written by the TypeScript stores (store/jsonFile.ts
// format) is read the way the TS store loads it (same defaults and legacy
// normalisation) and inserted in ONE transaction into <root>/data/shiba.db.
// Before committing, the import is verified:
//   - row counts per entity equal the JSON array lengths, and
//   - total tracked ms (timer sessions, app usage, coding sessions) read back
//     from the database equal the totals summed straight from the JSON.
// On any mismatch or error the transaction is rolled back, the half-made
// database files are deleted and an error is returned. The database is built
// under a temporary name and renamed into place only after a verified commit,
// so a crash mid-import never leaves a shiba.db behind.
//
// The JSON files are never modified or deleted; they stay as the backup.
// A file that exists but is not valid JSON fails the import (the TS app would
// silently treat it as empty and overwrite it on the next write).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/database.hpp"

namespace shiba::core {

struct ImportTotals {
  // Entity -> row count: timers, timerSessions, appUsageSessions, codingSessions,
  // importedCodingDays, projects, categories, tasks, alarms, countdownTimers,
  // notes, noteGroups, noteFiles, calendars, calendarEvents, achievementUnlocks,
  // overlayPins.
  std::map<std::string, int64_t> rows;
  int64_t timerSessionMs = 0;
  int64_t appUsageMs = 0;
  int64_t codingMs = 0;
  bool operator==(const ImportTotals&) const = default;
};

struct ImportReport {
  bool ok = false;
  bool imported = false;  // false: nothing to import (no JSON files) or db already present
  std::string error;
  ImportTotals json;  // computed from the files
  ImportTotals db;    // read back from the database before commit
  std::vector<std::string> filesRead;
  double elapsedMs = 0;
};

struct ImportOptions {
  // Test hook: runs inside the import transaction just before verification.
  std::function<void(Database&)> beforeVerify;
};

// The JSON file names the TypeScript stores write into <root>/data.
const std::vector<std::string>& legacyJsonFileNames();

// True when `dataDir` holds at least one of legacyJsonFileNames().
bool hasLegacyJson(const std::filesystem::path& dataDir);

// Imports dataDir's JSON files into a new database at dbPath (which must not
// exist). Never throws.
ImportReport importLegacyJson(const std::filesystem::path& dataDir, const std::filesystem::path& dbPath,
                              const ImportOptions& options = {});

struct OpenIdentityResult {
  std::shared_ptr<Database> db;       // null on error
  std::optional<ImportReport> import;  // set when an import ran
  std::string error;
};

// Opens <identityRoot>/data/shiba.db, importing the folder's JSON files first
// if the database does not exist yet. A folder with neither gets a fresh,
// empty database.
OpenIdentityResult openIdentityDatabase(const std::filesystem::path& identityRoot, const ImportOptions& options = {},
                                        const Database::Options& dbOptions = {});

}  // namespace shiba::core
