// TaskModal.tsx + MarkdownField.tsx + ImageGallery.tsx + RecurrenceField.tsx.
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../rich/markdown.hpp"
#include "../../widgets/util.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/recurrence.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "todo_data.hpp"
#include "todo_parts.hpp"

namespace shiba::ui::todo {
namespace {

std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// A rounded pill / chip button drawn by hand. Returns clicked.
bool chip(const char* id, const char* label, bool active, float fontSize, int weight, ImVec2 pad, float rounding,
          float fixedW = 0, float fixedH = 0) {
  const Tokens& t = tokens();
  const ImVec2 ts = textSize(label, fontSize, weight);
  const ImVec2 size(fixedW > 0 ? fixedW : ts.x + 2 * pad.x + 2, fixedH > 0 ? fixedH : fontSize * 1.5f + 2 * pad.y + 2);
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, size);
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const detail::Interaction ia = detail::interaction(ImGui::GetItemID(), hov, ImGui::IsItemActive());
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 q(p.x + size.x, p.y + size.y);
  // The chip recipe: neutral fill + hairline at rest, accent-soft when selected.
  if (active) {
    dl->AddRectFilled(p, q, detail::lerpColor(t.accentSoft, t.accentSoftHover, ia.hover), rounding);
  } else {
    dl->AddRectFilled(p, q, t.fillSubtle, rounding);
    if (ia.hover > 0.01f) dl->AddRectFilled(p, q, withAlpha(t.fillHover, ia.hover), rounding);
    dl->AddRect(p, q, t.hairline, rounding, 1.0f);
  }
  if (ia.press > 0.01f) dl->AddRectFilled(p, q, withAlpha(t.fillPressed, ia.press), rounding);
  const ImU32 col = active ? t.accentText : (hov ? t.textPrimary : t.textSecondary);
  drawText(dl, ImVec2(std::round(p.x + (size.x - ts.x) * 0.5f), std::round(p.y + (size.y - fontSize * 1.5f) * 0.5f)), label,
           TextStyle{fontSize, active ? std::max(weight, 600) : weight, col, 1.5f});
  return clicked;
}

void fieldLabel(const char* s) {
  TextStyle ls = tokens().type.caption;  // 12px
  ls.weight = 600;
  ls.color = tokens().textSecondary;
  ls.lineHeight = 1.5f;
  text(s, ls);
}

}  // namespace

// ---- MarkdownField ------------------------------------------------------------------

bool markdownField(const char* idStr, std::string* value, const char* placeholder, bool* previewing, float width) {
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const ImVec2 o = window->DC.CursorPos;
  bool changed = false;
  // Toolbar: padding 4px, gap 2px, sunken, border-bottom.
  const float tabH = 12.0f * 1.5f + 10;
  const float barH = tabH + 8 + 1;
  dl->AddRectFilled(ImVec2(o.x + 1, o.y + 1), ImVec2(o.x + width - 1, o.y + barH), t.inputBg, t.radiusMd - 1,
                    ImDrawFlags_RoundTop);
  dl->AddRectFilled(ImVec2(o.x + 1, o.y + 1), ImVec2(o.x + width - 1, o.y + barH), t.fillSubtle, t.radiusMd - 1,
                    ImDrawFlags_RoundTop);
  dl->AddLine(ImVec2(o.x, o.y + barH - 0.5f), ImVec2(o.x + width, o.y + barH - 0.5f), t.hairline);
  float x = o.x + 1 + 4;
  const char* labels[] = {"Write", "Preview"};
  for (int i = 0; i < 2; ++i) {
    const bool active = (i == 1) == *previewing;
    const float w = textSize(labels[i], 12.0f, 600).x + 20;
    ImGui::SetCursorScreenPos(ImVec2(x, o.y + 1 + 4));
    if (ImGui::InvisibleButton(labels[i], ImVec2(w, tabH))) {
      *previewing = i == 1;
      requestRedraw();
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImVec2 a(x, o.y + 5), b(x + w, o.y + 5 + tabH);
    if (active) {
      drawShadow(dl, a, b, t.radiusXs, t.glassShadowNear);
      dl->AddRectFilled(a, b, t.controlBg, t.radiusXs);
      drawInnerHighlight(dl, a, b, t.radiusXs, t.glassHighlight);
    } else if (hov) {
      dl->AddRectFilled(a, b, t.fillHover, t.radiusXs);
    }
    drawText(dl, ImVec2(x + 10, o.y + 5 + 5), labels[i], TextStyle{12.0f, 600, active ? t.textPrimary : t.textSecondary, 1.5f});
    x += w + 2;
  }
  float bodyH;
  bool focused = false;
  const ImVec2 bodyMin(o.x + 1, o.y + barH);
  if (*previewing) {
    const float innerW = width - 2 - 24;
    const bool empty = trim(*value).empty();
    const float contentH = empty ? 12.5f * 1.5f : rich::markdownHeight(*value, innerW, {13.0f});
    bodyH = std::max(132.0f, contentH + 20);
    dl->AddRectFilled(bodyMin, ImVec2(o.x + width - 1, bodyMin.y + bodyH), t.inputBg, t.radiusMd - 1, ImDrawFlags_RoundBottom);
    ImGui::SetCursorScreenPos(ImVec2(bodyMin.x + 12, bodyMin.y + 10));
    if (empty) text("Nothing to preview yet.", TextStyle{12.5f, 400, t.textTertiary, 1.5f});
    else rich::markdown("##preview", *value, {13.0f, 1.5f, 1.6f, innerW});
  } else {
    bodyH = 6 * 13.0f * 1.5f + 20;  // rows={6}
    dl->AddRectFilled(bodyMin, ImVec2(o.x + width - 1, bodyMin.y + bodyH), t.inputBg, t.radiusMd - 1, ImDrawFlags_RoundBottom);
    ImGui::SetCursorScreenPos(bodyMin);
    rich::InputStyle is;
    is.fontSize = 13.0f;
    is.padding = ImVec2(10, 10);
    is.border = false;
    is.focusOutline = false;
    is.transparent = true;
    is.multiline = true;
    is.height = bodyH;
    is.width = width - 2;
    is.placeholder = placeholder;
    is.rounding = 0;
    const rich::InputResult ir = rich::input("##textarea", value, is);
    changed = ir.changed;
    focused = ir.active;
  }
  const ImVec2 fieldMax(o.x + width, bodyMin.y + bodyH + 1);
  const float focusT = tween(ImGui::GetID("##md-focus"), focused ? 1.0f : 0.0f, 140, Ease::Ease);
  dl->AddRect(o, fieldMax, detail::lerpColor(t.inputBorder, t.accentText, focusT), t.radiusMd, 1.0f);
  if (focusT > 0.01f)
    dl->AddRect(ImVec2(o.x - 2.5f, o.y - 2.5f), ImVec2(fieldMax.x + 2.5f, fieldMax.y + 2.5f), withAlpha(t.focusRing, focusT),
                t.radiusMd + 2.5f, 3.0f);
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, barH + bodyH + 1));
  ImGui::PopID();
  return changed;
}

// ---- ImageGallery -------------------------------------------------------------------

bool imageGallery(const char* idStr, std::vector<std::string>* images, float width) {
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  bool changed = false;
  float x = o.x, y = o.y;
  auto place = [&]() {
    if (x > o.x && x + 64 > o.x + width + 0.5f) {
      x = o.x;
      y += 64 + 8;
    }
  };
  std::optional<size_t> removeAt;
  for (size_t i = 0; i < images->size(); ++i) {
    place();
    const ImVec2 a(x, y), b(x + 64, y + 64);
    dl->AddRectFilled(a, b, t.fillSubtle, t.radiusSm);
    if (auto tex = rich::imageTexture((*images)[i])) drawImage(dl, *tex, a, b, ImageFit::Cover, t.radiusSm);
    dl->AddRect(a, b, t.hairline, t.radiusSm, 1.0f);
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetCursorScreenPos(ImVec2(b.x - 2 - 18, a.y + 2));
    if (ImGui::InvisibleButton("##remove", ImVec2(18, 18))) removeAt = i;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    const ImVec2 rc(b.x - 2 - 9, a.y + 2 + 9);
    dl->AddCircleFilled(rc, 9, rgba(0, 0, 0, 0.55f), 20);
    drawIcon(dl, IconId::Close, ImVec2(rc.x - 6, rc.y - 6), 12.0f, IM_COL32_WHITE);
    x += 64 + 8;
  }
  place();
  {
    const ImVec2 a(x, y), b(x + 64, y + 64);
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##add", ImVec2(64, 64))) {
      rich::showOpenFileDialog(rich::imageFilters(), true, [images](std::vector<std::string> picked) {
        // The modal state outlives the dialog (it is static per open task).
        for (const auto& p : picked)
          if (auto saved = rich::saveImageFrom(p)) images->push_back(*saved);
      });
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->AddRectFilled(a, b, hov ? t.fillHover : t.fillSubtle, t.radiusSm);
    detail::drawDashedRoundedRect(dl, a, b, t.radiusSm, hov ? t.inputBorderHover : t.border, 1.0f, 4.0f, 3.0f);
    drawIcon(dl, IconId::Plus, ImVec2(a.x + 23, a.y + 23), 18.0f, hov ? t.textSecondary : t.textTertiary);
  }
  if (removeAt) {
    rich::deleteImageIfExists((*images)[*removeAt]);
    images->erase(images->begin() + static_cast<long>(*removeAt));
    changed = true;
  }
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, y + 64 - o.y));
  ImGui::PopID();
  return changed;
}

// ---- RecurrenceField ----------------------------------------------------------------

bool recurrenceField(const char* idStr, std::optional<Recurrence>* value, int completionCount, float width) {
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  bool changed = false;
  const bool enabled = value->has_value();
  // Toggle row: padding 9px 12px; gap 10px.
  {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float h = 20 + 18 + 2;
    const ImVec2 b(a.x + width, a.y + h);
    if (ImGui::InvisibleButton("##toggle", ImVec2(width, h))) {
      *value = enabled ? std::nullopt : std::optional<Recurrence>(core::emptyRecurrence(RecurrenceMode::Daily));
      changed = true;
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float hoverT = tween(ImGui::GetID("##row-hover"), hov ? 1.0f : 0.0f, 140, Ease::Ease);
    dl->AddRectFilled(a, b, t.fillSubtle, t.radiusMd);
    if (hoverT > 0.01f) dl->AddRectFilled(a, b, withAlpha(t.fillHover, hoverT), t.radiusMd);
    dl->AddRect(a, b, enabled ? mix(t.accentText, t.inputBorder, 0.45f) : t.hairline, t.radiusMd, 1.0f);
    float x = a.x + 13;
    drawIcon(dl, IconId::Repeat, ImVec2(x, a.y + (h - 14) * 0.5f), 14.0f, t.accentText);
    x += 14 + 10;
    x += drawText(dl, ImVec2(x, std::round(a.y + (h - 19.5f) * 0.5f)), "Repeats", TextStyle{13.0f, 600, t.textPrimary, 1.5f}) + 10;
    if (completionCount > 0)
      drawText(dl, ImVec2(x, a.y + (h - 17.25f) * 0.5f), "completed " + std::to_string(completionCount) + "\xC3\x97",
               TextStyle{11.5f, 600, t.textTertiary, 1.5f});
    const ImVec2 sa(b.x - 13 - 36, a.y + (h - 20) * 0.5f), sb(sa.x + 36, sa.y + 20);
    const float on = tween(ImGui::GetID("##sw"), enabled ? 1.0f : 0.0f, 140, Ease::Ease);
    // The toggle look: sunken track, accent sheen when on, white knob with a soft shadow.
    dl->AddRectFilled(sa, sb, t.fillPressed, 10.0f);
    if (on > 0.01f) fillAccentSheen(dl, sa, sb, 10.0f, on);
    const ImVec2 kc(sa.x + 2 + 8 + 16 * on, sa.y + 10);
    dl->AddCircleFilled(ImVec2(kc.x, kc.y + 0.75f), 8.5f, t.glassShadowNear.color, 20);
    dl->AddCircleFilled(kc, 8.0f, IM_COL32_WHITE, 20);
  }
  if (value->has_value()) {
    Recurrence& r = **value;
    gap(12);
    // Body: padding 12px; border; surface 60%.
    const ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    const float innerW = width - 26;
    ImGui::SetCursorScreenPos(ImVec2(a.x + 13, a.y + 13));
    ImGui::BeginGroup();
    {
      static const std::pair<RecurrenceMode, const char*> modes[] = {{RecurrenceMode::Daily, "Daily"},
                                                                     {RecurrenceMode::Weekly, "Weekly"},
                                                                     {RecurrenceMode::Biweekly, "Every 2 weeks"},
                                                                     {RecurrenceMode::Monthly, "Monthly"},
                                                                     {RecurrenceMode::Custom, "Custom"}};
      const float rowX = ImGui::GetCursorScreenPos().x;
      float used = 0;
      for (const auto& [mode, label] : modes) {
        const float w = textSize(label, 12.5f, 550).x + 26;
        if (used > 0 && used + w > innerW) {
          used = 0;
          gap(6);
        } else if (used > 0) {
          ImGui::SameLine(0, 6);
        }
        if (used == 0) ImGui::SetCursorScreenPos(ImVec2(rowX, ImGui::GetCursorScreenPos().y));
        if (chip(label, label, r.mode == mode, 12.5f, 550, ImVec2(12, 6), 999.0f)) {
          r.mode = mode;
          changed = true;
        }
        used += w + 6;
      }
    }
    if (r.mode == RecurrenceMode::Custom) {
      gap(12);
      // Segmented By week / By month
      const ImVec2 sp = ImGui::GetCursorScreenPos();
      const char* segs[] = {"By week", "By month"};
      float sw[2];
      for (int i = 0; i < 2; ++i) sw[i] = textSize(segs[i], 12.0f, 600).x + 28;
      const float segH = 18 + 10;
      dl->AddRectFilled(sp, ImVec2(sp.x + sw[0] + sw[1] + 4, sp.y + segH + 4), t.inputBg, 999.0f);
      dl->AddRect(sp, ImVec2(sp.x + sw[0] + sw[1] + 4, sp.y + segH + 4), t.inputBorder, 999.0f, 1.0f);
      float sx = sp.x + 2;
      for (int i = 0; i < 2; ++i) {
        const bool active = (i == 0) == (r.calendarMode == RecurrenceCalendarMode::Week);
        ImGui::SetCursorScreenPos(ImVec2(sx, sp.y + 2));
        if (ImGui::InvisibleButton(segs[i], ImVec2(sw[i], segH))) {
          r.calendarMode = i == 0 ? RecurrenceCalendarMode::Week : RecurrenceCalendarMode::Month;
          changed = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (active) {
          drawShadow(dl, ImVec2(sx, sp.y + 2), ImVec2(sx + sw[i], sp.y + 2 + segH), segH * 0.5f, t.glassShadowNear);
          dl->AddRectFilled(ImVec2(sx, sp.y + 2), ImVec2(sx + sw[i], sp.y + 2 + segH), t.dark ? t.controlBgHover : IM_COL32_WHITE, 999.0f);
        }
        drawText(dl, ImVec2(sx + 14, sp.y + 2 + 5), segs[i], TextStyle{12.0f, 600, active ? t.textPrimary : t.textSecondary, 1.5f});
        sx += sw[i];
      }
      ImGui::SetCursorScreenPos(sp);
      ImGui::Dummy(ImVec2(sw[0] + sw[1] + 4, segH + 4));
      gap(10);
      auto toggleIn = [&](std::vector<int>& list, int v) {
        auto it = std::find(list.begin(), list.end(), v);
        if (it != list.end()) list.erase(it);
        else list.push_back(v);
        changed = true;
      };
      if (r.calendarMode == RecurrenceCalendarMode::Week) {
        static const char* wd[] = {"S", "M", "T", "W", "T", "F", "S"};
        for (int d = 0; d < 7; ++d) {
          if (d > 0) ImGui::SameLine(0, 6);
          ImGui::PushID(d);
          const bool on = std::find(r.daysOfWeek.begin(), r.daysOfWeek.end(), d) != r.daysOfWeek.end();
          if (chip("##wd", wd[d], on, 12.5f, 650, ImVec2(0, 0), 999.0f, 34, 34)) toggleIn(r.daysOfWeek, d);
          ImGui::PopID();
        }
      } else {
        const float cell = (innerW - 6 * 5) / 7.0f;
        const ImVec2 gp = ImGui::GetCursorScreenPos();
        for (int d = 1; d <= 31; ++d) {
          const int idx = d - 1;
          ImGui::SetCursorScreenPos(ImVec2(gp.x + (cell + 5) * (idx % 7), gp.y + (cell + 5) * (idx / 7)));
          ImGui::PushID(100 + d);
          const bool on = std::find(r.daysOfMonth.begin(), r.daysOfMonth.end(), d) != r.daysOfMonth.end();
          if (chip("##md", std::to_string(d).c_str(), on, 12.0f, 600, ImVec2(0, 0), t.radiusSm, cell, cell))
            toggleIn(r.daysOfMonth, d);
          ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(gp);
        ImGui::Dummy(ImVec2(innerW, (cell + 5) * 5 - 5));
      }
    }
    gap(12);
    text("Completing this task keeps it checked, then it automatically resets when it's due again (with a 4-hour "
         "tolerance) \xE2\x80\x94 you'll get a notification when it's time.",
         TextStyle{11.5f, 400, t.textSecondary, 1.45f, true, innerW});
    ImGui::EndGroup();
    const float bottom = ImGui::GetItemRectMax().y + 13;
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(a, ImVec2(a.x + width, bottom), t.fillSubtle, t.radiusMd);
    dl->AddRect(a, ImVec2(a.x + width, bottom), t.hairline, t.radiusMd, 1.0f);
    split.Merge(dl);
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(ImVec2(width, bottom - a.y));
  }
  ImGui::PopID();
  if (changed) requestRedraw();
  return changed;
}

// ---- TaskModal ----------------------------------------------------------------------

namespace {

struct TaskModalState {
  std::string taskId;
  int lastFrame = -10;
  bool open = true;
  std::string name, description;
  std::vector<std::string> images;
  TaskPriority priority = TaskPriority::Medium;
  std::optional<TimeMs> deadline;
  std::string estimateMinutes, sprintNumber, linkedTimerId, timerTargetMinutes;
  std::optional<Recurrence> recurrence;
  bool previewing = false;
  bool confirmingDelete = false;
  std::string subtaskName;
  bool refocusSubtask = false;
  std::string modalId;
};
TaskModalState g_modal;

void initFrom(TaskModalState& s, const Task& task) {
  s = TaskModalState{};
  s.taskId = task.id;
  s.name = task.name;
  s.description = task.description;
  s.images = task.images;
  s.priority = task.priority;
  s.deadline = task.deadline;
  if (task.estimatedMs && *task.estimatedMs) s.estimateMinutes = std::to_string(std::llround(*task.estimatedMs / 60000.0));
  if (task.sprintNumber) s.sprintNumber = std::to_string(*task.sprintNumber);
  s.linkedTimerId = task.linkedTimerId.value_or("");
  if (task.timerTargetMs && *task.timerTargetMs) s.timerTargetMinutes = std::to_string(std::llround(*task.timerTargetMs / 60000.0));
  s.recurrence = task.recurrence;
  // Opening an existing task lands on Preview when it has a description.
  s.previewing = !trim(task.description).empty();
  s.modalId = "task-modal-" + task.id;
}

TaskFormInput buildInput(const TaskModalState& s) {
  TaskFormInput in;
  in.name = trim(s.name);
  in.description = s.description;
  in.images = s.images;
  in.priority = s.priority;
  in.deadline = s.deadline;
  const std::string est = trim(s.estimateMinutes);
  if (!est.empty()) {
    try {
      in.estimatedMs = static_cast<int64_t>(std::stod(est) * 60000.0);
    } catch (...) {
    }
  }
  const int sprint = std::atoi(s.sprintNumber.c_str());
  if (sprint > 0) in.sprintNumber = sprint;
  if (!s.linkedTimerId.empty()) {
    in.linkedTimerId = s.linkedTimerId;
    const int target = std::atoi(s.timerTargetMinutes.c_str());
    if (target > 0) in.timerTargetMs = static_cast<int64_t>(target) * 60000;
  }
  in.recurrence = s.recurrence;
  return in;
}

}  // namespace

TaskModalResult taskModal(const Task& task, const Project& project, const std::vector<const Task*>& subtasks,
                          const Task* parentTask, TimeMs now) {
  TaskModalResult result;
  TaskModalState& s = g_modal;
  const int frame = ImGui::GetFrameCount();
  if (s.taskId != task.id || s.lastFrame < frame - 1) initFrom(s, task);
  s.lastFrame = frame;
  const Tokens& t = tokens();
  const TodoData& data = useTodo();

  if (!beginModal("Edit task", &s.open, ModalOptions{560.0f, s.modalId.c_str()})) {
    if (!s.open) {
      result.action = TaskModalAction::Close;
      s.lastFrame = -10;
    }
    return result;
  }
  const float W = ImGui::GetContentRegionAvail().x;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  bool first = true;
  auto section = [&]() {
    if (!first) gap(16);  // .task-modal gap
    first = false;
  };

  if (parentTask) {
    section();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float tw = textSize("Go to parent task", 12.0f, 550).x;
    if (ImGui::InvisibleButton("##parent", ImVec2(13 + 6 + tw, 18))) result.action = TaskModalAction::GoToParent;
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImU32 c = hov ? t.accentText : t.textTertiary;
    drawIcon(dl, IconId::ArrowLeft, ImVec2(p.x, p.y + 2.5f), 13.0f, c);
    drawText(dl, ImVec2(p.x + 19, p.y), "Go to parent task", TextStyle{12.0f, 550, c, 1.5f});
  }

  // Status + name
  section();
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float nameH = 16.0f * 1.5f + 12;
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + (nameH - 19) * 0.5f));
    if (auto st = taskStatusControl("##status", task.priority, task.status)) setTaskStatus(task.id, *st);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 19 + 10, p.y));
    rich::InputStyle is;
    is.fontSize = 16.0f;
    is.weight = 600;
    is.padding = ImVec2(4, 6);
    is.border = false;
    is.focusOutline = false;
    is.transparent = true;
    is.placeholder = "Task name";
    is.width = W - 29;
    is.autoFocus = true;
    is.caretToEnd = true;
    rich::input("##name", &s.name, is);
  }

  section();
  markdownField("##description", &s.description, "Description (markdown supported)", &s.previewing, W);

  section();
  fieldLabel("Photos");
  gap(8);
  imageGallery("##photos", &s.images, W);

  // Grid: 2 columns, gap 14.
  section();
  {
    const float colW = std::floor((W - 14) / 2);
    rich::InputStyle in;
    in.width = colW;
    std::vector<std::function<void()>> cells;
    cells.push_back([&] {
      fieldLabel("Priority");
      gap(8);
      for (int i = 0; i < 4; ++i) {
        const TaskPriority p = kPriorities[i];
        if (i > 0) ImGui::SameLine(0, 6);
        const ImVec2 bs = priorityBadgeSize(p);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##prio", ImVec2(bs.x + 4, bs.y + 4))) s.priority = p;
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::PopID();
        drawPriorityBadge(dl, ImVec2(at.x + 2, at.y + 2), p);
        if (s.priority == p)
          dl->AddRect(ImVec2(at.x + 0.5f, at.y + 0.5f), ImVec2(at.x + bs.x + 3.5f, at.y + bs.y + 3.5f), t.accentText,
                      t.radiusXs + 2.0f, 1.5f);
      }
    });
    cells.push_back([&] {
      fieldLabel("Deadline");
      gap(8);
      rich::dateTimeField("##deadline", &s.deadline, true, in);
    });
    cells.push_back([&] {
      fieldLabel("Estimated time (minutes)");
      gap(8);
      rich::InputStyle n = in;
      n.placeholder = "e.g. 90";
      n.flags = ImGuiInputTextFlags_CharsDecimal;
      rich::input("##estimate", &s.estimateMinutes, n);
    });
    if (hasSprintConfig(project)) {
      cells.push_back([&] {
        fieldLabel("Sprint");
        gap(8);
        rich::InputStyle n = in;
        n.placeholder = "Backlog";
        n.flags = ImGuiInputTextFlags_CharsDecimal;
        rich::input("##sprint", &s.sprintNumber, n);
      });
    }
    cells.push_back([&] {
      fieldLabel("Time spent");
      gap(8);
      const bool running = task.runningSince.has_value();
      const ClockParts c = formatClock(static_cast<double>(core::currentElapsedMs(task, now)));
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const std::string clock = c.hh + ":" + c.mm + ":" + c.ss;
      TextStyle cs = t.type.statSmall;
      cs.lineHeight = 1.5f;
      const float tw = drawText(dl, ImVec2(p.x, std::round(p.y + (26 - lineBox(cs)) * 0.5f)), clock, cs);
      ImGui::SetCursorScreenPos(ImVec2(p.x + tw + 8, p.y));
      if (ImGui::InvisibleButton("##toggle-run", ImVec2(26, 26))) {
        if (running) pauseTask(task.id);
        else startTask(task.id);
      }
      const bool hov = ImGui::IsItemHovered();
      if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const ImVec2 bc(p.x + tw + 8 + 13, p.y + 13);
      if (running) {
        fillAccentSheen(dl, ImVec2(bc.x - 13, bc.y - 13), ImVec2(bc.x + 13, bc.y + 13), 13.0f);
        if (hov) dl->AddCircleFilled(bc, 13, withAlpha(IM_COL32_WHITE, 0.10f), 24);
      } else {
        dl->AddCircleFilled(bc, 13, hov ? t.fillPressed : t.fillSubtle, 24);
        dl->AddCircle(bc, 12.5f, t.hairline, 24, 1.0f);
      }
      drawIcon(dl, running ? IconId::Pause : IconId::Play, ImVec2(bc.x - 6.5f, bc.y - 6.5f), 13.0f,
               running ? t.accentContrast : t.textPrimary);
      if (running) requestRedrawIn(1000);
    });
    const ImVec2 g0 = ImGui::GetCursorScreenPos();
    float y = g0.y;
    for (size_t i = 0; i < cells.size(); i += 2) {
      float rowH = 0;
      for (size_t j = i; j < std::min(cells.size(), i + 2); ++j) {
        ImGui::SetCursorScreenPos(ImVec2(g0.x + (j - i) * (colW + 14), y));
        ImGui::PushID(static_cast<int>(j));
        ImGui::BeginGroup();
        cells[j]();
        ImGui::EndGroup();
        ImGui::PopID();
        rowH = std::max(rowH, ImGui::GetItemRectSize().y);
      }
      y += rowH + (i + 2 < cells.size() ? 14 : 0);
    }
    ImGui::SetCursorScreenPos(g0);
    ImGui::Dummy(ImVec2(W, y - g0.y));
  }

  // Linked timer
  section();
  {
    fieldLabel("Linked timer");
    gap(4);
    text("Pick a timer and a target \xE2\x80\x94 once it accumulates that much time, this task auto-finishes.",
         TextStyle{11.5f, 400, t.textSecondary, 1.5f, true, W});
    gap(8);
    std::vector<std::string> items{"No linked timer"};
    int current = 0;
    for (size_t i = 0; i < data.timers.size(); ++i) {
      items.push_back(data.timers[i].name);
      if (data.timers[i].id == s.linkedTimerId) current = static_cast<int>(i) + 1;
    }
    const bool linked = !s.linkedTimerId.empty();
    rich::SelectStyle ss;
    ss.fontSize = 14.0f;
    ss.weight = 400;
    ss.width = linked ? std::floor((W - 8) / 2) : W;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (rich::nativeSelect("##timer", &current, items, ss))
      s.linkedTimerId = current == 0 ? std::string() : data.timers[current - 1].id;
    if (!s.linkedTimerId.empty()) {
      ImGui::SetCursorScreenPos(ImVec2(p.x + ss.width + 8, p.y));
      rich::InputStyle n;
      n.width = W - ss.width - 8;
      n.placeholder = "Target minutes";
      n.flags = ImGuiInputTextFlags_CharsDecimal;
      rich::input("##target", &s.timerTargetMinutes, n);
    }
  }

  section();
  fieldLabel("Repeat");
  gap(8);
  recurrenceField("##repeat", &s.recurrence, task.completionCount, W);

  // Subtasks
  section();
  fieldLabel("Subtasks");
  gap(8);
  for (size_t i = 0; i < subtasks.size(); ++i) {
    const Task& sub = *subtasks[i];
    if (i > 0) gap(4);
    ImGui::PushID(sub.id.c_str());
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float rowH = 13.0f * 1.5f + 12;
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + (rowH - 19) * 0.5f));
    if (auto st = taskStatusControl("##substatus", sub.priority, sub.status)) setTaskStatus(sub.id, *st);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 19 + 8, p.y));
    const float bw = W - 27;
    if (ImGui::InvisibleButton("##open", ImVec2(bw, rowH))) {
      result.action = TaskModalAction::OpenSubtask;
      result.subtaskId = sub.id;
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
      dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), t.fillHover, t.radiusMd);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const bool done = sub.status == TaskStatus::Finished;
    const float nw = drawText(dl, ImVec2(p.x + 27 + 8, p.y + 6), ellipsize(sub.name, bw - 16, 13.0f, 400),
                              TextStyle{13.0f, 400, done ? t.textTertiary : t.textPrimary, 1.5f});
    if (done) rich::drawStrike(dl, ImVec2(p.x + 27 + 8, p.y + 6), nw, 13.0f, 1.5f, t.textTertiary);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(W, rowH));
    ImGui::PopID();
  }
  if (!subtasks.empty()) gap(8);
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ButtonOptions bo{ButtonVariant::Secondary, IconId::Plus, 14.0f};
    const ImVec2 bs = buttonSize("##add-subtask", bo);
    rich::InputStyle n;
    n.width = W - 8 - bs.x;
    n.placeholder = "Add a subtask\xE2\x80\xA6";
    if (s.refocusSubtask) {
      ImGui::SetKeyboardFocusHere();
      s.refocusSubtask = false;
    }
    const rich::InputResult r = rich::input("##subtask", &s.subtaskName, n);
    ImGui::SetCursorScreenPos(ImVec2(p.x + n.width + 8, p.y + (rich::inputHeight(n) - bs.y) * 0.5f));
    const bool clicked = button("##add-subtask", bo);
    if ((r.submitted || clicked) && !trim(s.subtaskName).empty()) {
      createTask(task.categoryId, task.id, blankTask(trim(s.subtaskName)));
      s.subtaskName.clear();
      s.refocusSubtask = r.submitted;
    }
  }

  // Nested confirm (drawn inside this modal so it stacks on top of it).
  if (rich::confirm("Delete this task?", "This also deletes its subtasks and photos. This can't be undone.",
                    &s.confirmingDelete) == rich::Confirm::Confirmed) {
    removeTask(task.id);
    result.action = TaskModalAction::Deleted;
  }

  if (modalFooter()) {
    const float innerW = 560.0f - 36.0f;
    const ButtonOptions save{ButtonVariant::Primary, std::nullopt, 15.0f, trim(s.name).empty()};
    const float spacing = innerW - rich::ghostDangerButtonWidth("Delete##task") - buttonSize("Cancel##task").x - 8 -
                          buttonSize("Save changes##task", save).x;
    if (rich::ghostDangerButton("Delete##task")) s.confirmingDelete = true;
    ImGui::SameLine(0, std::max(8.0f, spacing));
    if (button("Cancel##task", ButtonOptions{ButtonVariant::Ghost})) s.open = false;
    ImGui::SameLine(0, 8);
    if (button("Save changes##task", save) && !trim(s.name).empty()) {
      updateTask(task.id, buildInput(s));
      s.open = false;
    }
  }
  endModal();
  if (!s.open && result.action == TaskModalAction::None) result.action = TaskModalAction::Close;
  if (result.action != TaskModalAction::None) {
    // This modal is not drawn again (the stack moves on): close its popup now.
    s.open = false;
    rich::ensureModalClosed("Edit task", s.modalId.c_str());
    s.lastFrame = -10;
  }
  return result;
}

}  // namespace shiba::ui::todo
