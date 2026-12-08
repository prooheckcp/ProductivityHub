// Foreground-app sessions (src/main/store/appUsage.ts). See timers.hpp for the
// conventions. Publishes topics::kAppUsageChanged.
#pragma once

#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

std::vector<AppUsageSession> listAppUsageSessions(Database& db);
// Appends one session and credits developer-tools / gaming achievement time
// when the app is in those categories. Indexed insert: safe to call every minute.
bool appendAppUsageSession(Database& db, const AppUsageSession& session);
bool restoreAppUsageSessions(Database& db, const std::vector<AppUsageSession>& sessions);

// Indexed queries: sessions overlapping [startMs, endMs); one app's sessions.
std::vector<AppUsageSession> listAppUsageSessionsInRange(Database& db, TimeMs startMs, TimeMs endMs);
std::vector<AppUsageSession> listAppUsageSessionsForApp(Database& db, const std::string& appName);

}  // namespace shiba::core
