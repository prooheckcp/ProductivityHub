// Timers pinned to the floating overlay (src/main/store/overlayPins.ts). Keys
// are "t:<id>" for count-up timers and "c:<id>" for countdown timers. Publishes
// topics::kOverlayPinsChanged.
#pragma once

#include <string>
#include <vector>

#include "shiba/core/database.hpp"

namespace shiba::core {

std::vector<std::string> listOverlayPins(Database& db);
std::vector<std::string> setOverlayPin(Database& db, const std::string& key, bool pinned);
// Drop a pin when its timer is deleted.
bool removeOverlayPin(Database& db, const std::string& key);

}  // namespace shiba::core
