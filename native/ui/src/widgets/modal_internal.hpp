#pragma once

namespace shiba::ui {
// Closes modal popups whose beginModal() was not called during the previous
// frame. Called once per frame at the start of ui::drawFrame.
void closeStaleModals();
}  // namespace shiba::ui
