// components/EmptyState.tsx: dashed, sunken box with a centred title,
// description and optional action.
#pragma once

#include <functional>
#include <string>

namespace shiba::ui {

void emptyState(const std::string& title, const std::string& description = {},
                const std::function<void()>& action = nullptr);

}  // namespace shiba::ui
