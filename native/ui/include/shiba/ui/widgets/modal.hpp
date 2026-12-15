// components/Modal.tsx and ConfirmDialog.tsx: dimmed backdrop, centred panel
// with a header (title + close), a scrolling body and an optional footer.
// Escape and a mouse-down on the backdrop close it, as in the TypeScript.
//
//   if (ui::beginModal("Edit timer", &open)) {
//     ...body...
//     if (ui::modalFooter()) {
//       if (ui::button("Cancel", {.variant = ui::ButtonVariant::Ghost})) open = false;
//       ImGui::SameLine(0, 8);
//       if (ui::button("Save", {.variant = ui::ButtonVariant::Primary})) save();
//     }
//     ui::endModal();
//   }
#pragma once

#include <imgui.h>

#include <string>

namespace shiba::ui {

struct ModalOptions {
  float width = 480.0f;
  const char* id = nullptr;  // defaults to the title; set it when titles change
};

// Opens while *open is true; sets *open = false on Escape, backdrop click or ×.
bool beginModal(const std::string& title, bool* open, const ModalOptions& options = {});
// Starts the footer row (right-aligned, gap 8px between items via SameLine(0, 8)).
bool modalFooter();
void endModal();

enum class ConfirmResult { None, Confirmed, Cancelled };
// ConfirmDialog: width 380, Cancel (ghost) + confirm (danger or primary).
// Closes itself (sets *open = false) on either answer.
ConfirmResult confirmDialog(const std::string& title, const std::string& description, bool* open,
                            const std::string& confirmLabel = "Confirm", bool danger = true);

}  // namespace shiba::ui
