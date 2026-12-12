// components/UserChip.tsx: avatar + name + subtitle at the bottom of the
// sidebar, opening a small menu above it. Data comes from AppContext::user.
#pragma once

namespace shiba::ui {

inline constexpr float kUserChipHeight = 44.0f;

void userChip(float width);

}  // namespace shiba::ui
