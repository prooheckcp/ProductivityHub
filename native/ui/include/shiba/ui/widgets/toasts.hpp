// Transient notices published on core::topics::kToast ({"text", "kind"}), kind
// "info" (default), "success" or "error". Stacked top-centre, 4 s each.
#pragma once

#include <string>

namespace shiba::ui {

void showToast(const std::string& text, const std::string& kind = "info");
// Subscribes to the bus (once) and draws the stack. Called by the layout.
void initToasts();
void drawToasts();

}  // namespace shiba::ui
