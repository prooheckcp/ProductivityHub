// components/UserChip.tsx: avatar + name + subtitle at the bottom of the
// sidebar, opening a small menu above it. Data comes from AppContext::user.
#pragma once

namespace shiba::ui {

// Height userChip() takes: margin 8 + hairline 1 + padding 8 + the 40px button.
inline constexpr float kUserChipHeight = 8.0f + 1.0f + 8.0f + 40.0f;

void userChip();

}  // namespace shiba::ui
