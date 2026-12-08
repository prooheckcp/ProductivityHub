// features/timers/TimerFormModal.tsx + TimerFormModal.css, and the delete
// ConfirmDialog TimeTracker.tsx stacks on top of it.
#include <algorithm>
#include <cmath>

#include "screens/timers/controls.hpp"
#include "screens/timers/timer_images.hpp"
#include "screens/timers/timers_state.hpp"
#include "screens/timers/timers_ui.hpp"
#include "shiba/ui/widgets.hpp"
#include "widgets/util.hpp"

namespace shiba::ui::timers {
namespace {

// Uploads finish asynchronously (file dialog); they land here keyed by form.
struct PendingUpload {
  bool ready = false;
  std::string path;
};
PendingUpload g_upload;
bool g_uploading = false;

// discardUnsavedUpload(): an upload that was never saved is deleted.
void discardUnsavedUpload(const TimerForm& form, const Opt<std::string>& path) {
  if (path && path != form.initialImagePath) deleteImageIfExists(path);
}

// .timer-form__image-picker: 84x84, dashed border, sunken background.
void imagePicker(TimerForm& form) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + 84, window->DC.CursorPos.y + 84));
  ImGui::ItemSize(bb);
  const Press p = pressable("##image-picker", bb, g_uploading);
  ImDrawList* dl = window->DrawList;
  dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(p.hovered ? t.surfaceHover : t.surfaceSunken), t.radiusMd);
  std::shared_ptr<Texture> tex = form.imagePath ? userImage(*form.imagePath) : nullptr;
  if (tex) {
    drawImage(dl, *tex, bb.Min, bb.Max, ImageFit::Cover, t.radiusMd, detail::styleAlpha(IM_COL32_WHITE));
  } else {
    // placeholder: column, gap 4, ImageIcon 22 + 11px tertiary label.
    const char* label = g_uploading ? "Uploading…" : "Add photo";
    const float lw = textSize(label, 11.0f, 400).x;
    const float h = 22.0f + 4.0f + 11.0f * 1.5f;
    const float top = bb.Min.y + (84.0f - h) * 0.5f;
    drawIcon(dl, IconId::Image, ImVec2(bb.Min.x + 31, top), 22.0f, detail::styleAlpha(t.textTertiary));
    drawText(dl, ImVec2(bb.Min.x + (84 - lw) * 0.5f, top + 26.0f), label, TextStyle{11.0f, 400, detail::styleAlpha(t.textTertiary), 1.5f});
  }
  detail::drawDashedRoundedRect(dl, bb.Min, bb.Max, t.radiusMd, detail::styleAlpha(t.border), 1.0f, 3.0f, 3.0f);
  if (p.pressed) {
    g_uploading = true;
    pickImageFile([](const std::string& chosen) {
      g_upload.ready = true;
      g_upload.path = chosen;
    });
    // Cancelled dialogs never call back; clear the flag on the next frame the
    // dialog is gone (the app regains focus).
  }
}

}  // namespace

void openCreateForm(TimerForm& form) {
  form = TimerForm{};
  form.open = true;
  form.focusName = true;
}

void openEditForm(TimerForm& form, const Timer& timer) {
  form = TimerForm{};
  form.open = true;
  form.editingId = timer.id;
  form.name = timer.name;
  form.description = timer.description;
  form.imagePath = timer.imagePath;
  form.initialImagePath = timer.imagePath;
  form.focusName = true;
}

void timerFormModal(TimerForm& form) {
  if (!form.open) {
    // Keep calling with false so a popup closed from outside is dismissed.
    bool closed = false;
    beginModal("", &closed, ModalOptions{480.0f, "timer-form"});
    return;
  }
  const bool editing = !form.editingId.empty();
  if (editing && !findTimer(form.editingId)) {
    form.open = false;  // deleted elsewhere
    return;
  }
  // A finished upload replaces the current (unsaved) one.
  if (g_upload.ready) {
    g_upload.ready = false;
    g_uploading = false;
    if (auto saved = saveImageFrom(g_upload.path)) {
      discardUnsavedUpload(form, form.imagePath);
      form.imagePath = *saved;
    }
  }
  if (g_uploading && ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow) && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    g_uploading = false;  // dialog was cancelled

  const Tokens& t = tokens();
  bool open = true;
  const char* title = editing ? "Edit timer" : "New timer";
  bool submitted = false;
  bool cancelled = false;
  if (beginModal(title, &open, ModalOptions{480.0f, "timer-form"})) {
    imagePicker(form);
    gap(14);
    formLabel("Name");
    focusOnAppear(&form.focusName);
    const bool enter = textInput("##timer-name", &form.name,
                                 TextInputOptions{"e.g. Deep work", false, 0, false, 0, 12.5f, 550, ImGuiInputTextFlags_EnterReturnsTrue});
    gap(14);
    formLabel("Description");
    TextInputOptions desc;
    desc.placeholder = "What are you tracking?";
    desc.multiline = true;
    textInput("##timer-desc", &form.description, desc);

    const bool canSubmit = !trimmed(form.name).empty();
    if (enter && canSubmit) submitted = true;
    if (modalFooter()) {
      const char* saveLabel = editing ? "Save changes##timer-form" : "Create timer##timer-form";
      const float saveW = buttonSize(saveLabel).x;
      const float cancelW = buttonSize("Cancel##timer-form").x;
      if (editing) {
        // .timer-form__delete { margin-right: auto; color: var(--danger) }
        const float width = std::min(480.0f, std::min(ImGui::GetMainViewport()->Size.x * 0.92f,
                                                      ImGui::GetMainViewport()->Size.x - 48.0f));
        const float innerW = width - 36.0f;
        const float startX = ImGui::GetCursorScreenPos().x;
        if (coloredGhostButton("Delete##timer-form", t.danger)) form.confirmingDelete = true;
        const float delW = ImGui::GetItemRectMax().x - startX;
        ImGui::SameLine(0, std::max(8.0f, innerW - delW - cancelW - saveW - 8.0f));
      }
      if (button("Cancel##timer-form", ButtonOptions{ButtonVariant::Ghost})) cancelled = true;
      ImGui::SameLine(0, 8);
      if (button(saveLabel, ButtonOptions{ButtonVariant::Primary, std::nullopt, 15.0f, !canSubmit})) submitted = true;
    }
    {
      const ConfirmResult r =
          confirmDialog("Delete this timer?",
                        "This permanently deletes the timer and its photo. Past stats history for it will remain.",
                        &form.confirmingDelete, "Delete");
      if (r == ConfirmResult::Confirmed) {
        removeTimer(form.editingId);
        form.confirmingDelete = false;
        form.open = false;
        open = false;
      }
    }
    endModal();
  }
  if (!form.open) return;  // deleted

  if (submitted) {
    const TimerFormInput input{trimmed(form.name), trimmed(form.description), form.imagePath};
    if (editing)
      updateTimer(form.editingId, input);
    else
      createTimer(input);
    form.open = false;
    return;
  }
  if (cancelled || !open) {
    // handleCancel: Cancel, ×, Escape and backdrop all discard an unsaved upload.
    discardUnsavedUpload(form, form.imagePath);
    form.open = false;
  }
}

}  // namespace shiba::ui::timers
