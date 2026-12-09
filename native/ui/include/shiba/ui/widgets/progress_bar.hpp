// components/ProgressBar.tsx: 6px track, accent-gradient fill, percent label.
#pragma once

#include <imgui.h>

#include <string>

namespace shiba::ui {

void progressBar(float percent, const std::string* label = nullptr, const char* id = "##progress");

struct ProgressBarOptions {
  ImU32 labelColor = 0;      // 0: textSecondary (onBgText when onWallpaper)
  bool onWallpaper = false;  // straight on the wallpaper: onBgText label with its shadow, contrast-tinted track
};
void progressBar(float percent, const std::string* label, const char* id, const ProgressBarOptions& options);

}  // namespace shiba::ui
