// Port of utils/format.ts.
#pragma once

#include <cstdint>
#include <string>

namespace shiba::ui {

// 0s / 45s / 12m / 3h 7m
std::string formatDuration(double ms);
// Whole-minute counts from charts: 90 -> "1h 30m", 120 -> "2h", 0 -> "0m".
std::string formatMinutes(double minutes);

struct ClockParts {
  std::string hh, mm, ss;
};
ClockParts formatClock(double ms);
double clockToMs(double hh, double mm, double ss);

struct ClockPartsWithCentis : ClockParts {
  std::string cs;
};
ClockPartsWithCentis formatClockWithCentis(double ms);

}  // namespace shiba::ui
