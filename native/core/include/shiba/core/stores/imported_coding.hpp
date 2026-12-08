// Imported WakaTime history and the import job's state
// (src/main/store/importedCoding.ts). Publishes topics::kCodeSessionsChanged.
#pragma once

#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

std::vector<ImportedCodingDay> listImportedCodingDays(Database& db);
bool replaceImportedCodingDays(Database& db, const std::vector<ImportedCodingDay>& days);

// { status: 'idle' } when nothing was stored.
WakaTimeImportState getWakaTimeImportState(Database& db);
bool setWakaTimeImportState(Database& db, const WakaTimeImportState& state);

}  // namespace shiba::core
