// Small static catalogs and their lookups, ported from src/shared/:
//   codeTrackerConfig.ts, countries.ts, languageExtensions.ts, languages.ts,
//   usernames.ts, calendarColors.ts. (appLeaderboardCatalog.ts: app_categories.hpp.)
// Lists keep the TypeScript order (some UIs show them in that order).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace shiba::core {

// ---- codeTrackerConfig.ts ----------------------------------------------------

// Shared between the app and the VS Code extension (which can't import this
// file directly, being a separate npm package) — keep the two in sync by hand
// if this ever changes; see vscode-extension/README.md.
inline constexpr int kDefaultCodeTrackerPort = 51820;

// If no heartbeat has arrived in this long, the extension is treated as "not
// currently connected" (uninstalled, VS Code closed, etc.) rather than just
// idle — used both by Settings' status row and the Stats > Code install card.
inline constexpr int64_t kCodeTrackerConnectedWindowMs = 5 * 60 * 1000;

inline constexpr const char* kCodeTrackerMarketplaceUrl =
    "https://marketplace.visualstudio.com/items?itemName=VascoSoares.shiba-track-coding-tracker";

// ---- countries.ts --------------------------------------------------------------

// ISO 3166-1 alpha-2 country codes + display names, used for the profile country
// selector and the leaderboard country filter.
struct Country {
  const char* code;
  const char* name;
};

const std::vector<Country>& countries();
std::string countryName(const std::optional<std::string>& code);  // 'Unknown' for null
// Turn "US" into the regional-indicator flag (UTF-8).
std::string countryFlag(const std::optional<std::string>& code);
// The pure half of detectCountryCode(): region of a BCP 47 locale tag such as
// "en-US" if it names a listed country, else nullopt. (Reading the OS locale is
// platform/, the IP lookup is net/.)
std::optional<std::string> countryFromLocaleTag(const std::string& tag);

// ---- languageExtensions.ts -----------------------------------------------------

// Maps file extensions to a canonical display language name. VS Code's own
// `languageId` already covers mainstream languages, but obscure/newer ones
// (e.g. Luau) can come through as 'plaintext' or a third-party-extension-
// specific id, so we resolve from the file extension first and only fall
// back to whatever languageId the editor reported.
const std::vector<std::pair<const char*, const char*>>& extensionLanguageMap();
// The canonical languages we actually track (the values of the extension map).
// Coding time for anything else is excluded from Stats and the leaderboards.
bool isTrackedLanguage(std::string_view language);
// Canonical display language for a file, preferring the extension map and
// falling back to whatever languageId the editor reported (or 'Other').
std::string languageForFile(const std::string& fileName, const std::optional<std::string>& fallbackLanguageId = {});

// ---- languages.ts --------------------------------------------------------------

struct UiLanguage {
  const char* code;
  const char* name;        // English name
  const char* nativeName;  // what the picker shows
  const char* flag;
};

const std::vector<UiLanguage>& uiLanguages();
inline constexpr const char* kDefaultLanguage = "en";
bool isSupportedLanguage(const std::optional<std::string>& value);
// detectSystemLanguage() with the OS locale list passed in (navigator.languages
// followed by navigator.language). Only the primary subtag is considered.
std::string detectSystemLanguage(const std::vector<std::string>& localeTags);
// An explicit choice wins, otherwise the system's, otherwise English.
std::string resolveLanguage(const std::optional<std::string>& setting, const std::vector<std::string>& localeTags);

// ---- appLeaderboardCatalog.ts --------------------------------------------------
// Ported by core-data together with appCategories.ts: see
// shiba/core/app_categories.hpp (matchAppToItem, categoryForItem, catalogs).

// ---- usernames.ts --------------------------------------------------------------

// Fun random usernames assigned when a new account is created. `random` returns
// a double in [0, 1) like Math.random(); it is called three times.
std::string randomUsername(const std::function<double()>& random);
std::string randomUsername();

// ---- calendarColors.ts ---------------------------------------------------------

struct CalendarColor {
  const char* key;
  const char* label;
  const char* hex;
};

const std::vector<CalendarColor>& calendarColors();
inline constexpr const char* kDefaultCalendarColor = "indigo";
std::string calendarColorHex(const std::optional<std::string>& key);
// The palette entry closest to an arbitrary hex color. Google hands out its own
// colors and there's no mapping to ours, so "nearest" keeps a red calendar red
// instead of defaulting everything to indigo.
std::string nearestCalendarColor(const std::optional<std::string>& hex);
// Google's fixed event-color palette, keyed by the `colorId` its API returns.
std::optional<std::string> googleEventColor(const std::optional<std::string>& colorId);

}  // namespace shiba::core
