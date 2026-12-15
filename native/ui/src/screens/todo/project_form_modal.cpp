// ProjectFormModal.tsx + ProjectFormModal.css.
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../widgets/util.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "todo_parts.hpp"

namespace shiba::ui::todo {
namespace {

struct ProjectFormState {
  std::string key;  // which project (or "new") the state belongs to
  int lastFrame = -10;
  std::optional<std::string> initialImagePath;
  std::string name, description;
  std::optional<std::string> imagePath;
  std::string sprintSizeDays;
  std::optional<TimeMs> sprintStartDate;
};
ProjectFormState g_form;

std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// Drops an image picked in this session that was never saved.
void discardUnsavedUpload(const ProjectFormState& s, const std::optional<std::string>& path) {
  if (path && path != s.initialImagePath) rich::deleteImageIfExists(*path);
}

}  // namespace

ProjectFormResult projectFormModal(const Project* initial, bool* open, ProjectFormInput* out,
                                   const std::function<void()>& drawOnTop) {
  if (!*open) return ProjectFormResult::None;
  ProjectFormState& s = g_form;
  const std::string key = initial ? initial->id : std::string("new");
  const int frame = ImGui::GetFrameCount();
  if (*open && (s.key != key || s.lastFrame < frame - 1)) {
    s = ProjectFormState{};
    s.key = key;
    if (initial) {
      s.initialImagePath = initial->imagePath;
      s.name = initial->name;
      s.description = initial->description;
      s.imagePath = initial->imagePath;
      if (initial->sprintSizeDays) s.sprintSizeDays = std::to_string(*initial->sprintSizeDays);
      // The TS shows toISOString().slice(0, 10) (the UTC date) but saves local
      // midnight, which walks the date back a day east of UTC; use the local date.
      s.sprintStartDate = initial->sprintStartDate;
    }
  }
  s.lastFrame = frame;
  const char* title = initial ? "Project settings" : "New project";
  const std::string modalId = "project-form-" + key;
  ProjectFormResult result = ProjectFormResult::None;
  if (!beginModal(title, open, ModalOptions{480.0f, modalId.c_str()})) return result;
  const Tokens& t = tokens();
  const float W = ImGui::GetContentRegionAvail().x;
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Image picker: 84x84, dashed, sunken.
  {
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + 84, a.y + 84);
    if (ImGui::InvisibleButton("##picker", ImVec2(84, 84))) {
      rich::showOpenFileDialog(rich::imageFilters(), false, [](std::vector<std::string> picked) {
        if (picked.empty()) return;
        if (auto saved = rich::saveImageFrom(picked.front())) {
          discardUnsavedUpload(g_form, g_form.imagePath);
          g_form.imagePath = *saved;
        }
      });
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->AddRectFilled(a, b, hov ? t.fillHover : t.fillSubtle, t.radiusMd);
    std::shared_ptr<Texture> tex = s.imagePath ? rich::imageTexture(*s.imagePath) : nullptr;
    if (tex) {
      drawImage(dl, *tex, a, b, ImageFit::Cover, t.radiusMd);
    } else {
      const float tw = textSize("Add picture", 11.0f, 400).x;
      const float ch = 22 + 4 + 16.5f;
      drawIcon(dl, IconId::Image, ImVec2(a.x + 31, a.y + (84 - ch) * 0.5f), 22.0f, t.textTertiary);
      drawText(dl, ImVec2(a.x + (84 - tw) * 0.5f, a.y + (84 - ch) * 0.5f + 26), "Add picture",
               TextStyle{11.0f, 400, t.textTertiary, 1.5f});
    }
    if (!tex) detail::drawDashedRoundedRect(dl, a, b, t.radiusMd, hov ? t.inputBorderHover : t.border, 1.0f, 4.0f, 3.0f);
    else dl->AddRect(a, b, t.hairline, t.radiusMd, 1.0f);
  }
  gap(14);
  formLabel("Name");
  {
    rich::InputStyle is;
    is.fontSize = 12.5f;
    is.weight = 550;
    is.padding = ImVec2(10, 8);
    is.placeholder = "e.g. Website redesign";
    is.autoFocus = true;
    is.caretToEnd = true;
    rich::input("##name", &s.name, is);
  }
  gap(14);
  formLabel("Description");
  {
    rich::InputStyle is;
    is.fontSize = 12.5f;
    is.weight = 550;
    is.padding = ImVec2(10, 8);
    is.multiline = true;
    is.height = 3 * 12.5f * 1.5f + 18;
    is.placeholder = "What's this project about?";
    rich::input("##description", &s.description, is);
  }
  gap(14 + 4);
  text("Sprints", t.type.subheading);
  gap(14 - 8);
  text("Optional \xE2\x80\x94 set a sprint length and start date to enable sprint numbers on tasks. Leave blank to keep "
       "every task in Backlog.",
       TextStyle{11.5f, 400, t.textSecondary, 1.5f, true, W});
  gap(14);
  {
    const float colW = std::floor((W - 12) / 2);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    rich::InputStyle is;
    is.fontSize = 12.5f;
    is.weight = 550;
    is.padding = ImVec2(10, 8);
    is.width = colW;
    ImGui::BeginGroup();
    formLabel("Sprint length (days)");
    rich::InputStyle n = is;
    n.placeholder = "14";
    n.flags = ImGuiInputTextFlags_CharsDecimal;
    rich::input("##sprint-size", &s.sprintSizeDays, n);
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(p.x + colW + 12, p.y));
    ImGui::BeginGroup();
    formLabel("First sprint starts");
    rich::dateTimeField("##sprint-start", &s.sprintStartDate, false, is);
    ImGui::EndGroup();
  }

  if (drawOnTop) drawOnTop();

  bool close = false;
  if (modalFooter()) {
    const float innerW = 480.0f - 36.0f;
    const char* submitLabel = initial ? "Save changes##project" : "Create project##project";
    const ButtonOptions submit{ButtonVariant::Primary, std::nullopt, 15.0f, trim(s.name).empty()};
    if (initial) {
      const float spacing = innerW - rich::ghostDangerButtonWidth("Delete##project") - buttonSize("Cancel##project").x - 8 -
                            buttonSize(submitLabel, submit).x;
      if (rich::ghostDangerButton("Delete##project")) result = ProjectFormResult::DeleteRequested;
      ImGui::SameLine(0, std::max(8.0f, spacing));
    }
    if (button("Cancel##project", ButtonOptions{ButtonVariant::Ghost})) {
      discardUnsavedUpload(s, s.imagePath);
      result = ProjectFormResult::Closed;
      close = true;
    }
    ImGui::SameLine(0, 8);
    if (button(submitLabel, submit) && !trim(s.name).empty()) {
      out->name = trim(s.name);
      out->description = trim(s.description);
      out->imagePath = s.imagePath;
      const int size = std::atoi(s.sprintSizeDays.c_str());
      out->sprintSizeDays = size > 0 ? std::optional<int>(size) : std::nullopt;
      out->sprintStartDate = s.sprintStartDate;
      result = ProjectFormResult::Submitted;
      close = true;
    }
  }
  endModal();
  if (!*open && result == ProjectFormResult::None) {
    discardUnsavedUpload(s, s.imagePath);
    result = ProjectFormResult::Closed;
  }
  if (close || !*open) {
    *open = false;
    rich::ensureModalClosed(title, modalId.c_str());
    s.lastFrame = -10;
  }
  return result;
}

}  // namespace shiba::ui::todo
