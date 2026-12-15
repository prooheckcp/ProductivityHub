// App settings (src/main/store/settings.ts): one JSON document merged over the
// defaults in models.hpp (language null = follow the OS). Publishes
// topics::kSettingsChanged.
#pragma once

#include <optional>
#include <string>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// Partial<AppSettings>. For nullable fields the outer optional says "present",
// the inner one is the value (nullopt = null).
struct AppSettingsPatch {
  std::optional<std::string> backgroundGradient;
  std::optional<FontChoice> font;
  std::optional<std::optional<std::string>> textColor;
  std::optional<bool> launchAtLogin;
  std::optional<bool> showTimerOverlay;
  std::optional<std::optional<std::string>> language;
  std::optional<std::string> overlayCorner;
  std::optional<std::string> overlayDisplay;
};

AppSettings getSettings(Database& db);
AppSettings updateSettings(Database& db, const AppSettingsPatch& patch);
bool setSettings(Database& db, const AppSettings& settings);

}  // namespace shiba::core
