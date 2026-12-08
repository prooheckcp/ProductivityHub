#include "shiba/ui/format.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace shiba::ui {
namespace {

std::string pad2(long long n) {
  char buf[24];
  std::snprintf(buf, sizeof buf, "%02lld", n);
  return buf;
}

}  // namespace

std::string formatDuration(double ms) {
  if (!std::isfinite(ms) || ms <= 0) return "0s";
  const long long totalSeconds = static_cast<long long>(std::floor(ms / 1000));
  const long long hours = totalSeconds / 3600;
  const long long minutes = (totalSeconds % 3600) / 60;
  if (hours > 0) return std::to_string(hours) + "h " + std::to_string(minutes) + "m";
  if (minutes > 0) return std::to_string(minutes) + "m";
  return std::to_string(totalSeconds) + "s";
}

std::string formatMinutes(double minutes) {
  if (!std::isfinite(minutes) || minutes <= 0) return "0m";
  // Math.round: halves round toward +infinity.
  const long long total = static_cast<long long>(std::floor(minutes + 0.5));
  const long long hours = total / 60;
  const long long mins = total % 60;
  if (hours > 0) return mins > 0 ? std::to_string(hours) + "h " + std::to_string(mins) + "m" : std::to_string(hours) + "h";
  return std::to_string(mins) + "m";
}

ClockParts formatClock(double ms) {
  const long long totalSeconds = std::max(0LL, static_cast<long long>(std::floor(ms / 1000)));
  return {pad2(totalSeconds / 3600), pad2((totalSeconds % 3600) / 60), pad2(totalSeconds % 60)};
}

double clockToMs(double hh, double mm, double ss) {
  return ((std::max(0.0, hh) * 60 + std::max(0.0, mm)) * 60 + std::max(0.0, ss)) * 1000;
}

ClockPartsWithCentis formatClockWithCentis(double ms) {
  const double clamped = std::max(0.0, ms);
  ClockPartsWithCentis out;
  static_cast<ClockParts&>(out) = formatClock(clamped);
  out.cs = pad2(static_cast<long long>(std::floor(std::fmod(clamped, 1000.0) / 10)));
  return out;
}

}  // namespace shiba::ui
