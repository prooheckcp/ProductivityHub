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

// .timer-form__image-picker: 84x84 sunken glass well with a soft dashed outline.
void imagePicker(TimerForm& form) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + 84, window->DC.CursorPos.y + 84));
  ImGui::ItemSize(bb);
  const Press p = pressable("##image-picker", bb, g_uploading);
  ImDrawList* dl = window->DrawList;
  const detail::Interaction in = detail::interaction(ImGui::GetID("##image-picker"), p.hovered, p.held);
  dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(t.inputBg), t.radiusMd);
  if (in.hover > 0) dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.fillHover, in.hover)), t.radiusMd);
  if (in.press > 0) dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.fillPressed, in.press)), t.radiusMd);
  std::shared_ptr<Texture> tex = form.imagePath ? userImage(*form.imagePath) : nullptr;
  if (tex) {
    drawImage(dl, *tex, bb.Min, bb.Max, ImageFit::Cover, t.radiusMd, detail::styleAlpha(IM_COL32_WHITE));
    dl->AddRect(bb.Min, bb.Max, detail::styleAlpha(t.inputBorder), t.radiusMd, 1.0f);
  } else {
    // placeholder: column, gap 4, ImageIcon 22 + caption label.
    const char* label = g_uploading ? "Uploading…" : "Add photo";
    TextStyle ls = t.type.caption;
    ls.color = detail::styleAlpha(mix(t.textSecondary, t.textTertiary, in.hover));
    const float lw = textSize(label, ls).x;
    const float h = 22.0f + 4.0f + lineBox(ls);
    const float top = std::round(bb.Min.y + (84.0f - h) * 0.5f);
    drawIcon(dl, IconId::Image, ImVec2(bb.Min.x + 31, top), 22.0f, ls.color);
    drawText(dl, ImVec2(std::round(bb.Min.x + (84 - lw) * 0.5f), top + 26.0f), label, ls);
    detail::drawDashedRoundedRect(dl, bb.Min, bb.Max, t.radiusMd, detail::styleAlpha(mix(t.inputBorderHover, t.inputBorder, in.hover)),
                                  1.0f, 3.0f, 3.0f);
  }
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
                                 [] {
                                   TextInputOptions o;
                                   o.placeholder = "e.g. Deep work";
                                   o.flags = ImGuiInputTextFlags_EnterReturnsTrue;
                                   return o;
                                 }());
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
        const float innerW = width - 36.0f;  // modal body padding 18 x 2
        const float startX = ImGui::GetCursorScreenPos().x;
        if (coloredGhostButton("Delete##timer-form", t.danger)) form.confirmingDelete = true;
        const float delW = ImGui::GetItemRectMax().x - startX;
        ImGui::SameLine(0, std::max(space::x2, innerW - delW - cancelW - saveW - space::x2));
      }
      if (button("Cancel##timer-form", ButtonOptions{ButtonVariant::Ghost})) cancelled = true;
      ImGui::SameLine(0, space::x2);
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
