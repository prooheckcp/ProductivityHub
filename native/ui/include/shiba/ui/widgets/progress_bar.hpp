// components/ProgressBar.tsx: 6px track, accent-gradient fill, percent label.
#pragma once

#include <string>

namespace shiba::ui {

void progressBar(float percent, const std::string* label = nullptr, const char* id = "##progress");

}  // namespace shiba::ui
