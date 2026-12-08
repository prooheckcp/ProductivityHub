// components/PageHeader.tsx: title + optional subtitle on the themed background,
// optional right-aligned actions, 28px bottom margin.
#pragma once

#include <functional>
#include <string>

namespace shiba::ui {

void pageHeader(const std::string& title, const std::string& subtitle = {},
                const std::function<void()>& actions = nullptr);

}  // namespace shiba::ui
