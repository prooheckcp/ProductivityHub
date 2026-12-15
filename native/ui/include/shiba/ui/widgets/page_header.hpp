// components/PageHeader.tsx: title + optional subtitle on the themed background,
// optional right-aligned actions, 28px bottom margin.
#pragma once

#include <functional>
#include <string>

namespace shiba::ui {

void pageHeader(const std::string& title, const std::string& subtitle = {},
                const std::function<void()>& actions = nullptr);

// Space the header keeps clear at its right edge (px), for chrome floating over
// the content's top-right corner (the Home wallpaper toggle). The app layout
// sets it each frame before drawing the screen; 0 = none.
void setPageHeaderTrailingInset(float px);

}  // namespace shiba::ui
