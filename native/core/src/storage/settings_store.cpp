#include <algorithm>

#include "shiba/core/events.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/settings.hpp"
#include "storage/rows.hpp"

namespace shiba::core {
namespace {

// { ...DEFAULT_SETTINGS, ...stored }: from_json starts from the defaults.
AppSettings loadSettings(Database& db) {
  auto raw = rows::kvGet(db, rows::kKvSettings);
  if (!raw) return AppSettings{};
  return rows::fromJsonText<AppSettings>(*raw);
}

std::vector<std::string> loadPins(Database& db) {
  std::vector<std::string> pins;
  auto raw = rows::kvGet(db, rows::kKvOverlayPins);
  if (!raw) return pins;
  auto j = nlohmann::json::parse(*raw, nullptr, false);
  if (!j.is_array()) return pins;
  for (const auto& v : j)
    if (v.is_string()) pins.push_back(v.get<std::string>());
  return pins;
}

void savePins(Database& db, const std::vector<std::string>& pins) {
  rows::kvSet(db, rows::kKvOverlayPins, nlohmann::json(pins).dump());
}

}  // namespace

// ---- settings.ts ------------------------------------------------------------------

AppSettings getSettings(Database& db) {
  AppSettings out;
  db.read([&] { out = loadSettings(db); });
  return out;
}

AppSettings updateSettings(Database& db, const AppSettingsPatch& patch) {
  AppSettings merged;
  const bool ok = db.transaction([&] {
    merged = loadSettings(db);
    if (patch.backgroundGradient) merged.backgroundGradient = *patch.backgroundGradient;
    if (patch.font) merged.font = *patch.font;
    if (patch.textColor) merged.textColor = *patch.textColor;
    if (patch.launchAtLogin) merged.launchAtLogin = *patch.launchAtLogin;
    if (patch.showTimerOverlay) merged.showTimerOverlay = *patch.showTimerOverlay;
    if (patch.language) merged.language = *patch.language;
    if (patch.overlayCorner) merged.overlayCorner = *patch.overlayCorner;
    if (patch.overlayDisplay) merged.overlayDisplay = *patch.overlayDisplay;
    rows::kvSet(db, rows::kKvSettings, rows::toJsonText(merged));
    db.notify(topics::kSettingsChanged);
  });
  if (!ok) return getSettings(db);
  return merged;
}

bool setSettings(Database& db, const AppSettings& settings) {
  return db.transaction([&] {
    rows::kvSet(db, rows::kKvSettings, rows::toJsonText(settings));
    db.notify(topics::kSettingsChanged);
  });
}

// ---- overlayPins.ts ---------------------------------------------------------------

std::vector<std::string> listOverlayPins(Database& db) {
  std::vector<std::string> out;
  db.read([&] { out = loadPins(db); });
  return out;
}

std::vector<std::string> setOverlayPin(Database& db, const std::string& key, bool pinned) {
  std::vector<std::string> next;
  const bool ok = db.transaction([&] {
    // new Set(list): duplicates collapse, first position kept.
    next.clear();
    for (const auto& k : loadPins(db))
      if (std::find(next.begin(), next.end(), k) == next.end()) next.push_back(k);
    auto it = std::find(next.begin(), next.end(), key);
    if (pinned && it == next.end()) next.push_back(key);
    if (!pinned && it != next.end()) next.erase(it);
    savePins(db, next);
    db.notify(topics::kOverlayPinsChanged);
  });
  if (!ok) return listOverlayPins(db);
  return next;
}

bool removeOverlayPin(Database& db, const std::string& key) {
  return db.transaction([&] {
    auto current = loadPins(db);
    if (std::find(current.begin(), current.end(), key) == current.end()) return;
    current.erase(std::remove(current.begin(), current.end(), key), current.end());
    savePins(db, current);
    db.notify(topics::kOverlayPinsChanged);
  });
}

}  // namespace shiba::core
