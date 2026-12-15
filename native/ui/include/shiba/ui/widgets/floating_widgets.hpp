// FloatingWidgets.css: the bottom-right stack (right 24px, bottom 24px,
// column-reverse, gap 12px) holding the corner timers and clock widgets. Each
// widget draws its own content; return false to take no space this frame.
#pragma once

#include <functional>
#include <string>

namespace shiba::ui {

// Lower `order` sits lower in the stack (first child of column-reverse).
void addFloatingWidget(const std::string& id, int order, std::function<bool()> draw);
void removeFloatingWidget(const std::string& id);
void drawFloatingWidgets();

}  // namespace shiba::ui
