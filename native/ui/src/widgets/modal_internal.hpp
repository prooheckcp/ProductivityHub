#pragma once

namespace shiba::ui {
// Closes modal popups whose beginModal() was not called this frame. Called once
// per frame by ui::drawFrame after all screens have drawn.
void closeStaleModals();
}  // namespace shiba::ui
