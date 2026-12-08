// Coding sessions from the editor extension (src/main/store/codeSessions.ts).
// See timers.hpp for the conventions. Publishes topics::kCodeSessionsChanged.
#pragma once

#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

std::vector<CodingSession> listCodingSessions(Database& db);
// Appends and credits coding achievement time.
bool appendCodingSession(Database& db, const CodingSession& session);
bool restoreCodingSessions(Database& db, const std::vector<CodingSession>& sessions);
bool resetCodingSessions(Database& db);

// Indexed queries: sessions overlapping [startMs, endMs); one language's sessions.
std::vector<CodingSession> listCodingSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs);
std::vector<CodingSession> listCodingSessionsForLanguage(Database& db, const std::string& language);

}  // namespace shiba::core
