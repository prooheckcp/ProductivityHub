// One model for every place that shows timers outside their own screens: the
// desktop overlay, the in-app corner and the tray menu. Holds the timers, the
// countdowns and the overlay pins (reloaded on data events), and the actions
// those places share. UI thread only.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace shiba::ui::quick {

struct Item {
  std::string key;  // "t:<id>" / "c:<id>", as in the overlay pins
  bool isTimer = true;
  std::string id;
  std::string name;
  std::optional<std::string> imagePath;
  bool running = false;
  bool pinned = false;
  int64_t ms = 0;         // elapsed (timer) or remaining (countdown) at `now`
  int64_t updatedAt = 0;  // last start, pause or edit
};

// Subscribes to the data events. Idempotent.
void init();

std::vector<Item> all(int64_t nowMs);
std::vector<Item> pinned(int64_t nowMs);
bool anyPinned();
// Running ones, then the `recentCount` most recently used of the others.
struct Groups {
  std::vector<Item> active;
  std::vector<Item> recent;
};
Groups groups(int64_t nowMs, size_t recentCount);

// The item's cover image on disk: its own picture, or the default one.
std::string coverFile(const std::optional<std::string>& imagePath);

// "1:02:03"-style clock as the timer screens print it.
std::string clockText(const Item& item);

// Shows the main window with this timer open.
void openInApp(const Item& item);

// Starts, resumes or pauses. Starting also pins, as the timer screens do.
void togglePlay(const std::string& key);
void setPinned(const std::string& key, bool pinned);

// Milliseconds until the displayed second of any running item changes, -1 when
// nothing in `items` runs.
int msToNextTick(const std::vector<Item>& items);

// The desktop overlay is on screen. Pinned timers show in exactly one place:
// the in-app corner leaves them out meanwhile.
bool overlayShowing();
void setOverlayShowing(bool showing);

}  // namespace shiba::ui::quick
