// App -> category lookups (src/shared/appCategories.ts) and the curated
// leaderboard catalogue they fall back to (src/shared/appLeaderboardCatalog.ts).
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shiba::core {

// ---- appLeaderboardCatalog.ts ---------------------------------------------------

enum class AppLeaderboardCategory { Devtools, Games };  // 'devtools' | 'games'
const char* toString(AppLeaderboardCategory c);

struct CatalogItem {
  std::string name;
  std::vector<std::string> aliases;
};

const std::vector<CatalogItem>& devToolsCatalog();  // DEV_TOOLS
const std::vector<CatalogItem>& gamesCatalog();     // GAMES

struct CatalogMatch {
  AppLeaderboardCategory category = AppLeaderboardCategory::Devtools;
  std::string item;  // canonical item name, e.g. "VS Code"
};

// Map a tracked app name to a catalog item, or nullopt if it's not one we rank.
// Exact alias first, then substring match for aliases of 5+ characters; dev
// tools are checked before games (so "Roblox Studio" is a tool, not "Roblox").
std::optional<CatalogMatch> matchAppToItem(std::string_view appName);

// Canonical item name -> its category.
std::optional<AppLeaderboardCategory> categoryForItem(std::string_view item);

// ---- appCategories.ts ---------------------------------------------------------------

// Only the curated explicit map (no games-catalog fallback). Used as an override
// ahead of OS metadata (macOS calls Safari "Productivity"; we want Web Browser).
std::optional<std::string> lookupExplicitCategory(std::string_view appName);

// Explicit map, then the games catalogue ("Games").
std::optional<std::string> lookupKnownCategory(std::string_view appName);

bool isDevToolsApp(std::string_view appName);  // lookupKnownCategory == "Developer Tools"
bool isGameApp(std::string_view appName);      // lookupKnownCategory == "Games"

}  // namespace shiba::core
