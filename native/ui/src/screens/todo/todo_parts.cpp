#include "todo_parts.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../widgets/util.hpp"
#include "shiba/core/recurrence.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::todo {

// ---- sprintMath.ts -----------------------------------------------------------------

namespace {
constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
}

bool hasSprintConfig(const Project& p) {
  return p.sprintSizeDays && *p.sprintSizeDays > 0 && p.sprintStartDate.has_value();
}

std::optional<int> currentSprintNumber(const Project& p, TimeMs now) {
  if (!hasSprintConfig(p)) return std::nullopt;
  const int64_t sizeMs = static_cast<int64_t>(*p.sprintSizeDays) * kDayMs;
  const int64_t elapsed = now - *p.sprintStartDate;
  if (elapsed < 0) return std::nullopt;
  return static_cast<int>(elapsed / sizeMs) + 1;
}

std::string formatSprintLabel(const Project& p, int n) {
  if (!hasSprintConfig(p)) return "Sprint " + std::to_string(n);
  const int64_t sizeMs = static_cast<int64_t>(*p.sprintSizeDays) * kDayMs;
  const TimeMs start = *p.sprintStartDate + (n - 1) * sizeMs;
  return "Sprint " + std::to_string(n) + " (" + rich::formatShortDate(start) + " \xE2\x80\x93 " +
         rich::formatShortDate(start + sizeMs) + ")";
}

// ---- taskStatus.ts / PriorityBadge -------------------------------------------------

const TaskStatus kStatuses[4] = {TaskStatus::Todo, TaskStatus::InProgress, TaskStatus::UnderReview, TaskStatus::Finished};
const TaskPriority kPriorities[4] = {TaskPriority::Low, TaskPriority::Medium, TaskPriority::High, TaskPriority::Urgent};

const char* statusLabel(TaskStatus s) {
  switch (s) {
    case TaskStatus::Todo: return "To-do";
    case TaskStatus::InProgress: return "In progress";
    case TaskStatus::UnderReview: return "Under review";
    case TaskStatus::Finished: return "Finished";
  }
  return "";
}

const char* priorityLabel(TaskPriority p) {
  switch (p) {
    case TaskPriority::Low: return "Low";
    case TaskPriority::Medium: return "Medium";
    case TaskPriority::High: return "High";
    case TaskPriority::Urgent: return "Urgent";
  }
  return "";
}

namespace {
const ImU32 kBlue = IM_COL32(0x3b, 0x82, 0xf6, 255);
const ImU32 kAmber = IM_COL32(0xf5, 0x9e, 0x0b, 255);
const ImU32 kAmberText = IM_COL32(0xb4, 0x53, 0x09, 255);
}  // namespace

ImU32 priorityColor(TaskPriority p) {
  switch (p) {
    case TaskPriority::Low: return tokens().textTertiary;
    case TaskPriority::Medium: return kBlue;
    case TaskPriority::High: return kAmber;
    case TaskPriority::Urgent: return tokens().danger;
  }
  return kBlue;
}

ImVec2 priorityBadgeSize(TaskPriority p) {
  // padding 2px 8px; 11px / 650; line-height 1.6
  return ImVec2(textSize(priorityLabel(p), 11.0f, 650).x + 16.0f, 11.0f * 1.6f + 4.0f);
}

void drawPriorityBadge(ImDrawList* dl, ImVec2 pos, TaskPriority p) {
  const Tokens& t = tokens();
  ImU32 bg, fg;
  switch (p) {
    case TaskPriority::Low: bg = setAlpha(t.textTertiary, 0.16f); fg = t.textSecondary; break;
    case TaskPriority::Medium: bg = setAlpha(kBlue, 0.16f); fg = kBlue; break;
    case TaskPriority::High: bg = setAlpha(kAmber, 0.18f); fg = kAmberText; break;
    default: bg = setAlpha(t.danger, 0.18f); fg = t.danger; break;
  }
  const ImVec2 sz = priorityBadgeSize(p);
  dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), bg, sz.y * 0.5f);
  drawText(dl, ImVec2(pos.x + 8, pos.y + 2), priorityLabel(p), TextStyle{11.0f, 650, fg, 1.6f});
}

// ---- TaskStatusControl --------------------------------------------------------------

namespace {

void statusGlyph(ImDrawList* dl, ImVec2 center, TaskStatus s, ImU32 color) {
  if (s == TaskStatus::InProgress) drawIcon(dl, IconId::Play, ImVec2(center.x - 5, center.y - 5), 10.0f, color);
  else if (s == TaskStatus::UnderReview) drawIcon(dl, IconId::Eye, ImVec2(center.x - 6, center.y - 6), 12.0f, color);
  else if (s == TaskStatus::Finished) drawIcon(dl, IconId::Check, ImVec2(center.x - 6, center.y - 6), 12.0f, color);
}

// Alpha-multiplies the vertices added since `start` (CSS opacity on a block).
void fadeVertices(ImDrawList* dl, int start, float alpha) {
  for (int i = start; i < dl->VtxBuffer.Size; ++i) {
    ImU32& c = dl->VtxBuffer[i].col;
    const unsigned a = (c >> IM_COL32_A_SHIFT) & 0xFF;
    c = (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a * alpha) << IM_COL32_A_SHIFT);
  }
}

}  // namespace

std::optional<TaskStatus> taskStatusControl(const char* idStr, TaskPriority priority, TaskStatus status) {
  std::optional<TaskStatus> result;
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  if (ImGui::InvisibleButton("##circle", ImVec2(19, 19))) ImGui::OpenPopup("##status-menu");
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 c(pos.x + 9.5f, pos.y + 9.5f);
  const ImU32 pc = priorityColor(priority);
  ImU32 ring = priority == TaskPriority::Low ? setAlpha(t.textTertiary, 0.55f) : pc;
  ImU32 fill = t.surface, glyph = IM_COL32_WHITE;
  if (status == TaskStatus::InProgress || status == TaskStatus::UnderReview) {
    switch (priority) {
      case TaskPriority::Low: fill = setAlpha(t.textTertiary, 0.22f); glyph = t.textSecondary; break;
      case TaskPriority::Medium: fill = setAlpha(kBlue, 0.22f); glyph = kBlue; break;
      case TaskPriority::High: fill = setAlpha(kAmber, 0.24f); glyph = kAmberText; break;
      case TaskPriority::Urgent: fill = setAlpha(t.danger, 0.22f); glyph = t.danger; break;
    }
  } else if (status == TaskStatus::Finished) {
    fill = pc;
    ring = 0;
  }
  dl->AddCircleFilled(c, 9.5f, fill, 24);
  if (ring) dl->AddCircle(c, 9.5f, ring, 24, 1.5f);  // strokes sit inside the outline
  statusGlyph(dl, c, status, glyph);

  detail::PanelStyle ps;
  ps.width = 160.0f;
  ps.padding = ImVec2(6, 6);
  ps.rounding = t.radiusMd;
  if (detail::beginPanelPopup("##status-menu", ImVec2(pos.x, pos.y + 19 + 6), ps)) {
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 4; ++i) {
      const TaskStatus opt = kStatuses[i];
      ImGui::PushID(i);
      if (i > 0) ImGui::Dummy(ImVec2(0, 2));  // gap: 2px
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const float w = ps.width - 2 * ps.padding.x;
      const float h = 12.5f * 1.5f + 14.0f;  // padding 7px 8px
      if (ImGui::InvisibleButton("##opt", ImVec2(w, h))) {
        result = opt;
        ImGui::CloseCurrentPopup();
      }
      const bool hov = ImGui::IsItemHovered();
      const bool active = opt == status;
      if (active) pdl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), setAlpha(t.accent, 0.10f), t.radiusSm);
      else if (hov) pdl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), t.surfaceHover, t.radiusSm);
      if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const ImVec2 dc(p.x + 8 + 8, p.y + h * 0.5f);
      pdl->AddCircleFilled(dc, 8.0f, pc, 20);
      statusGlyph(pdl, dc, opt, IM_COL32_WHITE);
      drawText(pdl, ImVec2(p.x + 8 + 16 + 8, p.y + 7), statusLabel(opt),
               TextStyle{12.5f, 550, active ? t.accent : t.textPrimary, 1.5f});
      ImGui::PopID();
    }
    detail::endPanelPopup();
  }
  ImGui::PopID();
  if (result) requestRedraw();
  return result;
}

void progressBarWidth(float percent, const std::string& label, float width, const char* id) {
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  const float savedC = w->ContentRegionRect.Max.x, savedW = w->WorkRect.Max.x;
  const float maxX = std::min(savedW, w->DC.CursorPos.x + width);
  w->ContentRegionRect.Max.x = maxX;
  w->WorkRect.Max.x = maxX;
  progressBar(percent, &label, id);
  w->ContentRegionRect.Max.x = savedC;
  w->WorkRect.Max.x = savedW;
}

// ---- TaskRow / TaskTree -------------------------------------------------------------

namespace {

std::set<std::string> g_expandedTasks;  // TaskTree `expanded` state per task

struct Progress {
  int completed, total;
};

constexpr float kNameH = 13.5f * 1.5f;

float taskRowHeight(bool hasProgress, bool border) {
  const float meta = 11.0f * 1.6f + 4.0f;
  float body = kNameH + 3 + meta;
  if (hasProgress) body += 3 + 2 + 11.0f * 1.5f;
  return body + 16 + (border ? 1 : 0);
}

// Returns the row height.
float taskRow(const Task& task, ImVec2 pos, float width, int subtaskCount, bool expandable, bool expanded,
              std::optional<Progress> progress, bool border, const CategoryCallbacks& cb) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const bool hasProgress = progress && progress->total > 0;
  const float h = taskRowHeight(hasProgress, border);
  const ImVec2 rmin(pos.x - 6, pos.y), rmax(pos.x + width + 6, pos.y + h - (border ? 1 : 0));
  const bool hovered = ImGui::IsMouseHoveringRect(rmin, rmax) && ImGui::IsWindowHovered();
  const float bgT = tween(ImGui::GetID(("##rowbg" + task.id).c_str()), hovered ? 1.0f : 0.0f, 120, Ease::Ease);
  if (bgT > 0) dl->AddRectFilled(rmin, rmax, withAlpha(t.surfaceHover, bgT), t.radiusSm);
  if (border) dl->AddLine(ImVec2(rmin.x, rmax.y + 0.5f), ImVec2(rmax.x, rmax.y + 0.5f), t.border);
  const float contentH = h - 16 - (border ? 1 : 0);
  const float cy = pos.y + 8 + contentH * 0.5f;
  ImGui::PushID(task.id.c_str());

  // Expand chevron (20x20) or spacer.
  float x = pos.x;
  if (expandable) {
    ImGui::SetCursorScreenPos(ImVec2(x, cy - 10));
    if (ImGui::InvisibleButton("##expand", ImVec2(20, 20))) {
      if (expanded) g_expandedTasks.erase(task.id);
      else g_expandedTasks.insert(task.id);
      requestRedraw();
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
      dl->AddCircleFilled(ImVec2(x + 10, cy), 10, t.surfaceHover, 20);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const float deg = tween(ImGui::GetID("##chev"), expanded ? 180.0f : 0.0f, 140, Ease::Ease);
    rich::drawChevron(dl, ImVec2(x + 3.5f, cy - 6.5f), 13.0f, hov ? t.textPrimary : t.textTertiary, deg);
  }
  x += 20 + 10;

  ImGui::SetCursorScreenPos(ImVec2(x, cy - 9.5f));
  if (auto s = taskStatusControl("##status", task.priority, task.status)) cb.onChangeTaskStatus(task.id, *s);
  x += 19 + 10;

  // Body: name, meta row, subtask progress.
  const float bodyW = std::max(10.0f, pos.x + width - x);
  const float bodyTop = pos.y + 8;
  const float bodyH = contentH;
  ImGui::SetCursorScreenPos(ImVec2(x, bodyTop));
  if (ImGui::InvisibleButton("##body", ImVec2(bodyW, bodyH))) cb.onOpenTask(task);
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const bool done = task.status == TaskStatus::Finished;
  const std::string name = ellipsize(task.name, bodyW, 13.5f, 400);
  const float nw = drawText(dl, ImVec2(x, bodyTop), name, TextStyle{13.5f, 400, done ? t.textTertiary : t.textPrimary, 1.5f});
  if (done) rich::drawStrike(dl, ImVec2(x, bodyTop), nw, 13.5f, 1.5f, t.textTertiary);

  const float metaY = bodyTop + kNameH + 3;
  const float metaH = 11.0f * 1.6f + 4.0f;
  float mx = x;
  drawPriorityBadge(dl, ImVec2(mx, metaY), task.priority);
  mx += priorityBadgeSize(task.priority).x + 8;
  if (task.recurrence) {
    const std::string desc = core::describeRecurrence(*task.recurrence);
    const float tw = textSize(desc, 10.5f, 600).x;
    const float ph = 10.5f * 1.5f + 2;
    const ImVec2 a(mx, metaY + (metaH - ph) * 0.5f), b(mx + 6 + 11 + 4 + tw + 8, a.y + ph);
    dl->AddRectFilled(a, b, setAlpha(t.accent, 0.14f), ph * 0.5f);
    drawIcon(dl, IconId::Repeat, ImVec2(a.x + 6, a.y + (ph - 11) * 0.5f), 11.0f, t.accent);
    drawText(dl, ImVec2(a.x + 6 + 11 + 4, a.y + 1), desc, TextStyle{10.5f, 600, t.accent, 1.5f});
    if (ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered()) {
      std::string tip = "Repeats: " + desc;
      if (task.completionCount > 0) tip += " \xC2\xB7 completed " + std::to_string(task.completionCount) + "\xC3\x97";
      ImGui::SetTooltip("%s", tip.c_str());
    }
    mx = b.x + 8;
  }
  if (task.deadline) {
    const bool overdue = *task.deadline < core::nowMs() && !done;
    const std::string s = rich::formatShortDateTime(*task.deadline);
    const TextStyle ds{11.0f, overdue ? 600 : 400, overdue ? t.danger : t.textTertiary, 1.5f};
    mx += drawText(dl, ImVec2(mx, metaY + (metaH - 16.5f) * 0.5f), s, ds) + 8;
  }
  if (subtaskCount > 0)
    drawText(dl, ImVec2(mx, metaY + (metaH - 16.5f) * 0.5f), std::to_string(subtaskCount) + " subtasks",
             TextStyle{11.0f, 400, t.textTertiary, 1.5f});
  if (hasProgress) {
    ImGui::SetCursorScreenPos(ImVec2(x, metaY + metaH + 3 + 2));
    const float pct = 100.0f * progress->completed / progress->total;
    progressBarWidth(pct, std::to_string(progress->completed) + "/" + std::to_string(progress->total) + " subtasks",
                     std::min(220.0f, bodyW), "##progress");
  }
  ImGui::PopID();
  return h;
}

std::vector<const Task*> childrenOf(const Task& task, const std::vector<const Task*>& all) {
  std::vector<const Task*> out;
  for (const Task* c : all)
    if (c->parentTaskId && *c->parentTaskId == task.id) out.push_back(c);
  // Finished subtasks sink to the bottom rather than getting their own
  // "Completed" header — at this depth another collapsible would be noise.
  std::stable_sort(out.begin(), out.end(), [](const Task* a, const Task* b) {
    return (a->status == TaskStatus::Finished) < (b->status == TaskStatus::Finished);
  });
  return out;
}

// Returns the height of the tree.
float taskTree(const Task& task, const std::vector<const Task*>& all, int depth, ImVec2 pos, float width,
               const CategoryCallbacks& cb) {
  if (depth > 0) {  // style={{ paddingLeft: 26 }}
    pos.x += 26;
    width -= 26;
  }
  const std::vector<const Task*> children = childrenOf(task, all);
  int completed = 0;
  for (const Task* c : children) completed += c->status == TaskStatus::Finished;
  const bool expanded = g_expandedTasks.count(task.id) > 0;
  const bool showChildren = expanded && !children.empty();
  std::optional<Progress> progress;
  if (!children.empty()) progress = Progress{completed, static_cast<int>(children.size())};
  float y = pos.y;
  // .task-row:last-child has no border: only an expanded row has a next sibling.
  y += taskRow(task, ImVec2(pos.x, y), width, static_cast<int>(children.size()), !children.empty(), expanded, progress,
               showChildren, cb);
  if (showChildren) {
    // .task-tree__children: border-left 1px; margin-left 10px.
    const float top = y;
    for (const Task* c : children) y += taskTree(*c, all, depth + 1, ImVec2(pos.x + 11, y), width - 11, cb);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x + 10.5f, top), ImVec2(pos.x + 10.5f, y), tokens().border);
  }
  return y - pos.y;
}

struct CategoryState {
  bool adding = false;
  bool refocus = false;
  std::string newTaskName;
  bool collapsed = false;
  // Finished work starts hidden: it's a record, not a to-do list, and leaving it
  // expanded is what made the active tasks hard to pick out.
  bool showCompleted = false;
};
std::map<std::string, CategoryState> g_categoryState;

}  // namespace

void categorySection(const Category& category, const std::vector<const Task*>& tasks, bool isLast,
                     const CategoryCallbacks& cb) {
  const Tokens& t = tokens();
  CategoryState& st = g_categoryState[category.id];
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const ImVec2 start = window->DC.CursorPos;
  const float width = ImGui::GetContentRegionAvail().x;
  ImGui::PushID(category.id.c_str());

  std::vector<const Task*> activeTop, completedTop;
  int completedCount = 0;
  for (const Task* task : tasks) {
    completedCount += task->status == TaskStatus::Finished;
    if (task->parentTaskId) continue;
    (task->status == TaskStatus::Finished ? completedTop : activeTop).push_back(task);
  }
  const float percent = tasks.empty() ? 0.0f : 100.0f * completedCount / static_cast<float>(tasks.size());

  // ---- Header (padding 4px 2px, gap 12)
  float y = start.y + 10;  // .category-group padding-top
  const float headerH = 22.0f;
  const float hy = y + 4;
  {
    const float x0 = start.x + 2;
    const std::string name = rich::upperAscii(category.name);
    const std::string count = std::to_string(completedCount) + "/" + std::to_string(tasks.size());
    const float nameW = textSize(name, 13.0f, 650).x;
    const float countW = textSize(count, 11.5f, 400).x;
    const float maxBtnW = std::max(40.0f, width - 4 - 12 - 22 - 12 - 40);
    const float btnW = std::min(maxBtnW, 14 + 8 + nameW + 8 + countW);
    ImGui::SetCursorScreenPos(ImVec2(x0, hy));
    if (ImGui::InvisibleButton("##collapse", ImVec2(btnW, headerH))) {
      st.collapsed = !st.collapsed;
      requestRedraw();
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float deg = tween(ImGui::GetID("##chev"), st.collapsed ? -90.0f : 0.0f, 140, Ease::Ease);
    rich::drawChevron(dl, ImVec2(x0, hy + 4), 14.0f, t.textTertiary, deg);
    const float nx = x0 + 14 + 8;
    const std::string shown = ellipsize(name, btnW - 22 - 8 - countW, 13.0f, 650);
    const float sw = drawText(dl, ImVec2(nx, hy + (headerH - 19.5f) * 0.5f), shown, TextStyle{13.0f, 650, t.textPrimary, 1.5f});
    drawText(dl, ImVec2(nx + sw + 8, hy + (headerH - 17.25f) * 0.5f), count, TextStyle{11.5f, 400, t.textTertiary, 1.5f});
    // progress track
    const float tx0 = x0 + btnW + 12, tx1 = start.x + width - 2 - 22 - 12;
    if (tx1 > tx0) {
      const float ty = hy + headerH * 0.5f - 2;
      dl->AddRectFilled(ImVec2(tx0, ty), ImVec2(tx1, ty + 4), t.surfaceSunken, 2.0f);
      const float shownPct = tween(ImGui::GetID("##pct"), percent, 200, Ease::Ease);
      const float fw = (tx1 - tx0) * shownPct / 100.0f;
      if (fw > 0.5f) fillAccentGradient(dl, ImVec2(tx0, ty), ImVec2(tx0 + fw, ty + 4), 2.0f);
    }
    // delete
    const ImVec2 dp(start.x + width - 2 - 22, hy);
    ImGui::SetCursorScreenPos(dp);
    if (ImGui::InvisibleButton("##delete", ImVec2(22, 22))) cb.onDeleteCategory();
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
      dl->AddCircleFilled(ImVec2(dp.x + 11, dp.y + 11), 11, t.surfaceHover, 20);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    drawIcon(dl, IconId::Close, ImVec2(dp.x + 4.5f, dp.y + 4.5f), 13.0f, hov ? t.danger : t.textTertiary);
  }
  y = hy + headerH + 4;

  if (!st.collapsed) {
    y += 6;  // .category-group__tasks margin-top
    for (const Task* task : activeTop) y += taskTree(*task, tasks, 0, ImVec2(start.x, y), width, cb);

    // Add row
    y += 2;
    if (st.adding) {
      const float rowY = y + 4;
      rich::InputStyle is;
      is.fontSize = 13.0f;
      is.padding = ImVec2(8, 6);
      is.borderColor = t.accent;
      is.focusOutline = false;
      is.placeholder = "Task name\xE2\x80\xA6";
      const float addW = textSize("Add", 12.5f, 600).x + 20;
      is.width = width - 4 - 6 - addW;
      is.autoFocus = true;
      ImGui::SetCursorScreenPos(ImVec2(start.x + 2, rowY));
      if (st.refocus) {
        ImGui::SetKeyboardFocusHere();
        st.refocus = false;
      }
      const rich::InputResult r = rich::input("##add-input", &st.newTaskName, is);
      const float ih = rich::inputHeight(is);
      bool add = r.submitted;
      ImGui::SetCursorScreenPos(ImVec2(start.x + 2 + is.width + 6, rowY + (ih - (12.5f * 1.5f + 12)) * 0.5f));
      const ImVec2 bp = ImGui::GetCursorScreenPos();
      const ImVec2 bs(addW, 12.5f * 1.5f + 12);
      if (ImGui::InvisibleButton("##add-confirm", bs)) add = true;
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      fillAccentGradient(dl, bp, ImVec2(bp.x + bs.x, bp.y + bs.y), t.radiusSm);
      drawText(dl, ImVec2(bp.x + 10, bp.y + 6), "Add", TextStyle{12.5f, 600, t.accentContrast, 1.5f});
      if (add) {
        std::string name = st.newTaskName;
        name.erase(0, name.find_first_not_of(" \t\n"));
        name.erase(name.find_last_not_of(" \t\n") + 1);
        if (!name.empty()) {
          cb.onAddTask(name);
          st.newTaskName.clear();
        }
        st.refocus = r.submitted;
      } else if (r.escaped) {
        st.adding = false;
      } else if (r.deactivated && st.newTaskName.find_first_not_of(" \t\n") == std::string::npos &&
                 !ImGui::IsItemHovered()) {
        st.adding = false;
      }
      y = rowY + ih + 4;
    } else {
      const float rowH = 12.5f * 1.5f + 16;
      ImGui::SetCursorScreenPos(ImVec2(start.x, y));
      if (ImGui::InvisibleButton("##add-row", ImVec2(width, rowH))) {
        st.adding = true;
        requestRedraw();
      }
      const bool hov = ImGui::IsItemHovered();
      if (hov) {
        dl->AddRectFilled(ImVec2(start.x, y), ImVec2(start.x + width, y + rowH), t.surfaceHover, t.radiusSm);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      }
      const ImU32 c = hov ? t.textSecondary : t.textTertiary;
      drawIcon(dl, IconId::Plus, ImVec2(start.x + 6, y + (rowH - 13) * 0.5f), 13.0f, c);
      drawText(dl, ImVec2(start.x + 6 + 13 + 6, y + 8), "Add task", TextStyle{12.5f, 550, c, 1.5f});
      y += rowH;
    }

    // Completed
    if (!completedTop.empty()) {
      y += 6;
      detail::drawDashedRoundedRect(dl, ImVec2(start.x, y), ImVec2(start.x + width, y + 0.01f), 0.0f, t.border, 1.0f, 3.0f, 3.0f);
      y += 1 + 6;
      const float th = 20.5f + 10;
      ImGui::SetCursorScreenPos(ImVec2(start.x, y));
      if (ImGui::InvisibleButton("##completed", ImVec2(width, th))) {
        st.showCompleted = !st.showCompleted;
        requestRedraw();
      }
      const bool hov = ImGui::IsItemHovered();
      if (hov) {
        dl->AddRectFilled(ImVec2(start.x, y), ImVec2(start.x + width, y + th), t.surfaceHover, t.radiusSm);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      }
      const ImU32 c = hov ? t.textSecondary : t.textTertiary;
      const float deg = tween(ImGui::GetID("##cchev"), st.showCompleted ? 0.0f : -90.0f, 140, Ease::Ease);
      rich::drawChevron(dl, ImVec2(start.x + 4, y + (th - 13) * 0.5f), 13.0f, t.textTertiary, deg);
      const float lx = start.x + 4 + 13 + 6;
      const float lw = drawText(dl, ImVec2(lx, y + (th - 18) * 0.5f), "Completed", TextStyle{12.0f, 650, c, 1.5f});
      const std::string n = std::to_string(completedTop.size());
      const float pw = textSize(n, 11.0f, 650).x + 14 + 2;
      const ImVec2 pa(lx + lw + 6, y + 5), pb(pa.x + pw, pa.y + 20.5f);
      dl->AddRectFilled(pa, pb, t.surfaceSunken, 10.25f);
      dl->AddRect(pa, pb, t.border, 10.25f, 1.0f);
      drawText(dl, ImVec2(pa.x + 8, pa.y + 2), n, TextStyle{11.0f, 650, t.textTertiary, 1.5f});
      y += th;
      if (st.showCompleted) {
        // Dimmed as a block: everything inside is done.
        const int vtx = dl->VtxBuffer.Size;
        for (const Task* task : completedTop) y += taskTree(*task, tasks, 0, ImVec2(start.x, y), width, cb);
        fadeVertices(dl, vtx, 0.72f);
      }
    }
  }
  y += 14;  // padding-bottom
  if (!isLast) dl->AddLine(ImVec2(start.x, y - 0.5f), ImVec2(start.x + width, y - 0.5f), t.border);
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(width, y - start.y));
}

// ---- ProjectCard --------------------------------------------------------------------

float projectCardHeight(const Project& p, float width) {
  const float inner = width - 40;
  float h = 18 * 2;
  if (p.imagePath) h += 84 + 10;
  const float lines = std::max(1.0f, std::round(textSize(p.name, 14.5f, 650, inner - 22).y / glyphBoxHeight(14.5f, 650)));
  h += lines * 14.5f * 1.5f;
  h += 10 + 12.5f * 1.5f + 10 + 11.0f * 1.5f;
  return std::ceil(h);
}

int projectCard(const Project& p, const std::vector<const Task*>& tasks, float width, float height) {
  const Tokens& t = tokens();
  int result = 0;
  int completed = 0;
  for (const Task* task : tasks) completed += task->status == TaskStatus::Finished;
  const float percent = tasks.empty() ? 0.0f : 100.0f * completed / static_cast<float>(tasks.size());
  CardOptions co;
  co.padding = ImVec2(20, 18);
  co.width = width;
  co.minHeight = height;
  ImGui::PushID(p.id.c_str());
  const ImGuiID cardId = beginCard("##project-card", co);
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const bool hovered = window->StateStorage.GetBool(cardId, false);
  ImDrawList* dl = window->DrawList;
  const ImVec2 c0 = ImGui::GetCursorScreenPos();
  const float inner = width - 40;
  if (p.imagePath) {
    const ImVec2 a(c0.x - 8, c0.y - 6), b(c0.x + inner + 8, c0.y - 6 + 90);
    if (auto tex = rich::imageTexture(*p.imagePath)) drawImage(dl, *tex, a, b, ImageFit::Cover, t.radiusMd);
    ImGui::Dummy(ImVec2(inner, 84));
    gap(10);
  }
  TextStyle ns{14.5f, 650, t.textPrimary, 1.5f, true, inner - 22};
  text(p.name, ns);
  gap(10);
  text(p.description.empty() ? "No description yet." : p.description,
       TextStyle{12.5f, 400, t.textTertiary, 1.5f, false, 0, true});
  gap(10);
  const std::string label = std::to_string(completed) + "/" + std::to_string(tasks.size());
  progressBar(percent, &label, "##p");
  // Edit button: absolute top 12 / right 12, 26px, visible on hover.
  const ImVec2 eb(c0.x - 20 + width - 12 - 26, c0.y - 18 + 12);
  ImGui::SetCursorScreenPos(eb);
  if (ImGui::InvisibleButton("##edit", ImVec2(26, 26))) result = 2;
  const bool ehov = ImGui::IsItemHovered();
  const float op = tween(ImGui::GetID("##editop"), hovered || ehov ? 1.0f : 0.0f, 120, Ease::Ease);
  if (op > 0) {
    if (ehov) dl->AddCircleFilled(ImVec2(eb.x + 13, eb.y + 13), 13, t.surfaceHover, 24);
    drawIcon(dl, IconId::Settings, ImVec2(eb.x + 6, eb.y + 6), 14.0f, withAlpha(ehov ? t.textPrimary : t.textTertiary, op));
  }
  if (ehov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (endCard() && result == 0) result = 1;
  if (hovered && result == 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImGui::PopID();
  return result;
}

}  // namespace shiba::ui::todo
