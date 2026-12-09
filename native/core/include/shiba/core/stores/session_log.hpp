// Incremental reads of the append-mostly logs: app usage sessions, coding
// sessions, timer sessions and imported coding days. A reader keeps a
// SessionLogCursor per table; each read returns only the rows appended since
// the cursor's last read. Anything that is not a plain append (a restore or
// clear, a row edited or deleted, another Database, i.e. an identity switch)
// makes the read a full one (`full` set, `rows` = the whole table), so the
// caller can replace its copy. Detection, all inside one locked read:
//  - Database::instanceId() and tableEpoch() (bumped by every UPDATE/DELETE the
//    stores run) must match the cursor;
//  - the row count must equal the cursor's count plus the rows read after it
//    (catches deletes the epoch could miss, e.g. raw SQL);
//  - the row at the cursor's last seq must still carry the same id.
// A cursor that never read anything gets a full read.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

struct SessionLogCursor {
  uint64_t dbInstance = 0;  // Database::instanceId() of the last read; 0 = never read
  uint64_t epoch = 0;       // Database::tableEpoch() at the last read
  int64_t lastSeq = 0;      // highest seq read
  int64_t count = 0;        // rows the reader holds
  std::string lastId;       // id of the row at lastSeq (empty for id-less tables)
};

template <class T>
struct SessionLogRead {
  bool full = false;   // true: `rows` is the whole table and replaces the reader's copy
  std::vector<T> rows;  // in seq order; appended rows only when !full
};

SessionLogRead<AppUsageSession> readAppUsageSessionsSince(Database& db, SessionLogCursor& cursor);
SessionLogRead<CodingSession> readCodingSessionsSince(Database& db, SessionLogCursor& cursor);
SessionLogRead<TimerSession> readTimerSessionsSince(Database& db, SessionLogCursor& cursor);
SessionLogRead<ImportedCodingDay> readImportedCodingDaysSince(Database& db, SessionLogCursor& cursor);

}  // namespace shiba::core
