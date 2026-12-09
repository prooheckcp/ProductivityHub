// pages/Todo.tsx and pages/ProjectDetail.tsx (+ their CSS).
//
// SHIBA_DEBUG_STATE (screenshots only):
//   todo.new-project     open the "New project" modal on /todo
//   todo.project-form    open "Project settings" for the first project on /todo
//   todo.task            on /todo/<id>: open the first top-level task in the TaskModal
//   todo.settings        on /todo/<id>: open the project's settings modal
//   todo.toast           show a sample RecurringTaskToast
// The route /todo/first is a screenshot alias for the project with the most tasks.
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../widgets/util.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "todo_data.hpp"
#include "todo_parts.hpp"

namespace shiba::ui::todo {

void showRecurringTaskToastForDebug(const std::string& name);  // recurring_task_toast.cpp

namespace {

std::string debugState() {
  const char* v = std::getenv("SHIBA_DEBUG_STATE");
  return v ? std::string(v) : std::string();
}

bool debugOnce(const char* key) {
  static std::set<std::string> used;
  if (debugState() != key || used.count(key)) return false;
  used.insert(key);
  return true;
}

std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::vector<const Task*> tasksForProject(const TodoData& d, const std::string& projectId) {
  std::set<std::string> cats;
  for (const auto& c : d.categories)
    if (c.projectId == projectId) cats.insert(c.id);
  std::vector<const Task*> out;
  for (const auto& t : d.tasks)
    if (cats.count(t.categoryId)) out.push_back(&t);
  return out;
}

// ---- Todo page ----------------------------------------------------------------------

struct TodoPageState {
  bool showCreate = false;
  std::string editingId;
  bool editOpen = false;
  bool deleting = false;
  std::string deletingId;
};
TodoPageState g_todo;

void drawTodo(const Route&) {
  const TodoData& d = useTodo();
  TodoPageState& st = g_todo;
  if (debugOnce("todo.new-project")) st.showCreate = true;
  if (debugOnce("todo.project-form") && !d.projects.empty()) {
    st.editingId = d.projects.front().id;
    st.editOpen = true;
  }
  if (debugOnce("todo.toast")) showRecurringTaskToastForDebug("Water the plants");

  pageHeader("To-Do", "Organize tasks by project, with categories and subtasks.", [&] {
    if (button("New Project##todo", ButtonOptions{ButtonVariant::Primary, IconId::Plus, 15.0f})) st.showCreate = true;
  });

  if (!d.loading && d.projects.empty()) {
    emptyState("No projects yet", "Create a project to start adding categories and tasks.", [&] {
      if (button("New Project##empty", ButtonOptions{ButtonVariant::Secondary, IconId::Plus, 15.0f})) st.showCreate = true;
    });
  }

  if (!d.projects.empty()) {
    // grid-template-columns: repeat(auto-fill, minmax(260px, 1fr)); gap: 14px
    const float avail = ImGui::GetContentRegionAvail().x;
    const int cols = std::max(1, static_cast<int>((avail + 14) / (260 + 14)));
    const float w = std::floor((avail - 14.0f * (cols - 1)) / cols);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    float y = origin.y;
    for (size_t i = 0; i < d.projects.size(); i += cols) {
      float rowH = 0;
      for (size_t j = i; j < std::min(d.projects.size(), i + cols); ++j) rowH = std::max(rowH, projectCardHeight(d.projects[j], w));
      for (size_t j = i; j < std::min(d.projects.size(), i + cols); ++j) {
        const Project& p = d.projects[j];
        ImGui::SetCursorScreenPos(ImVec2(origin.x + (j - i) * (w + 14), y));
        const int r = projectCard(p, tasksForProject(d, p.id), w, rowH);
        if (r == 1) navigate("/todo/" + p.id);
        if (r == 2) {
          st.editingId = p.id;
          st.editOpen = true;
        }
      }
      y += rowH + 14;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(avail, y - 14 - origin.y));
  }

  ProjectFormInput values;
  if (projectFormModal(nullptr, &st.showCreate, &values) == ProjectFormResult::Submitted) createProject(values);

  if (const Project* editing = findProject(d, st.editingId); editing && st.editOpen) {
    bool closeEditor = false;
    const Project copy = *editing;
    const ProjectFormResult r = projectFormModal(&copy, &st.editOpen, &values, [&] {
      if (rich::confirm("Delete this project?", "This deletes all of its categories and tasks. This can't be undone.",
                        &st.deleting) == rich::Confirm::Confirmed) {
        removeProject(copy.id);
        closeEditor = true;
      }
    });
    if (r == ProjectFormResult::Submitted) updateProject(copy.id, values);
    if (r == ProjectFormResult::DeleteRequested) st.deleting = true;
    if (closeEditor) {
      st.editOpen = false;
      rich::ensureModalClosed("Project settings", ("project-form-" + copy.id).c_str());
      st.editingId.clear();
    }
  }
}

// ---- ProjectDetail page -------------------------------------------------------------

enum class SortOption { None, Priority, Deadline, Sprint };

struct DetailState {
  std::string projectId;
  std::string newCategoryName;
  bool refocusCategory = false;
  std::vector<std::string> taskStack;
  std::string deletingCategoryId;
  bool deletingCategory = false;
  bool editingSettings = false;
  bool deletingProject = false;
  std::string search;
  int sortBy = 0;
  // 'all' | 'backlog' | sprint number
  int sprintFilterKind = 0;  // 0 all, 1 backlog, 2 number
  int sprintFilter = 0;
};
DetailState g_detail;

int priorityRank(TaskPriority p) {
  switch (p) {
    case TaskPriority::Urgent: return 0;
    case TaskPriority::High: return 1;
    case TaskPriority::Medium: return 2;
    case TaskPriority::Low: return 3;
  }
  return 2;
}

std::string toLower(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

void drawProjectDetail(const Route& route) {
  const TodoData& d = useTodo();
  std::string projectId = route.params.count("projectId") ? route.params.at("projectId") : std::string();
  if (projectId == "first" && !d.projects.empty()) {
    size_t best = 0, bestCount = 0;
    for (size_t i = 0; i < d.projects.size(); ++i) {
      const size_t n = tasksForProject(d, d.projects[i].id).size();
      if (n > bestCount) {
        best = i;
        bestCount = n;
      }
    }
    projectId = d.projects[best].id;
  }
  DetailState& st = g_detail;
  if (st.projectId != projectId) {
    st = DetailState{};
    st.projectId = projectId;
  }
  const Tokens& t = tokens();
  const Project* project = findProject(d, projectId);
  const TimeMs now = core::nowMs();

  if (!d.loading && !project) {
    emptyState("Project not found", "It may have been deleted.", [] {
      if (button("Back to projects##nf")) navigate("/todo");
    });
    return;
  }
  if (!project) return;
  const Project proj = *project;  // stable copy (actions reload the cache)

  // Categories (sorted by order) and the project's tasks.
  std::vector<const Category*> cats;
  for (const auto& c : d.categories)
    if (c.projectId == projectId) cats.push_back(&c);
  std::stable_sort(cats.begin(), cats.end(), [](const Category* a, const Category* b) { return a->order < b->order; });
  const std::vector<const Task*> projectTasks = tasksForProject(d, projectId);
  int completedCount = 0;
  for (const Task* task : projectTasks) completedCount += task->status == TaskStatus::Finished;
  const float overallPercent = projectTasks.empty() ? 0.0f : 100.0f * completedCount / projectTasks.size();

  std::set<int> sprintSet;
  for (const Task* task : projectTasks)
    if (task->sprintNumber) sprintSet.insert(*task->sprintNumber);
  if (hasSprintConfig(proj))
    if (auto cur = currentSprintNumber(proj, now))
      for (int i = *cur; i < *cur + 3; ++i) sprintSet.insert(i);
  const std::vector<int> sprintNumbers(sprintSet.begin(), sprintSet.end());

  std::vector<const Task*> visible = projectTasks;
  if (!trim(st.search).empty()) {
    const std::string q = toLower(trim(st.search));
    std::erase_if(visible, [&](const Task* task) { return toLower(task->name).find(q) == std::string::npos; });
  }
  if (st.sprintFilterKind == 1) std::erase_if(visible, [](const Task* task) { return task->sprintNumber.has_value(); });
  if (st.sprintFilterKind == 2)
    std::erase_if(visible, [&](const Task* task) { return task->sprintNumber != st.sprintFilter; });
  const auto nullsLast = [](auto a, auto b) {
    if (!a && !b) return false;
    if (!a) return false;
    if (!b) return true;
    return *a < *b;
  };
  if (st.sortBy == 1)
    std::stable_sort(visible.begin(), visible.end(),
                     [](const Task* a, const Task* b) { return priorityRank(a->priority) < priorityRank(b->priority); });
  else if (st.sortBy == 2)
    std::stable_sort(visible.begin(), visible.end(), [&](const Task* a, const Task* b) { return nullsLast(a->deadline, b->deadline); });
  else if (st.sortBy == 3)
    std::stable_sort(visible.begin(), visible.end(),
                     [&](const Task* a, const Task* b) { return nullsLast(a->sprintNumber, b->sprintNumber); });

  if (debugOnce("todo.task")) {
    for (const Category* c : cats) {
      for (const Task* task : projectTasks)
        if (task->categoryId == c->id && !task->parentTaskId) {
          st.taskStack = {task->id};
          break;
        }
      if (!st.taskStack.empty()) break;
    }
  }
  if (debugOnce("todo.settings")) st.editingSettings = true;

  // ← All projects
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const std::string label = "\xE2\x86\x90 All projects";
    const ImVec2 sz = textSize(label, 12.5f, 550);
    const bool clicked = ImGui::InvisibleButton("##back", ImVec2(sz.x, 12.5f * 1.5f));
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    TextStyle ts{12.5f, 550, t.onBgText, 1.5f};
    ts.shadow = true;
    ts.opacity = tween(ImGui::GetID("##backop"), hov ? 1.0f : 0.75f, 120, Ease::Ease);
    drawText(ImGui::GetWindowDrawList(), p, label, ts);
    if (clicked) navigate("/todo");
    gap(12);
  }

  pageHeader(proj.name, proj.description.empty() ? "No description yet." : proj.description, [&] {
    if (button("Settings##detail", ButtonOptions{ButtonVariant::Secondary, IconId::Settings, 14.0f})) st.editingSettings = true;
  });

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float avail = ImGui::GetContentRegionAvail().x;
  if (proj.imagePath) {
    if (auto tex = rich::imageTexture(*proj.imagePath)) {
      const ImVec2 sz = tex->size();
      const float h = std::min(160.0f, avail * sz.y / std::max(1.0f, sz.x));
      const ImVec2 p = ImGui::GetCursorScreenPos();
      drawImage(dl, *tex, p, ImVec2(p.x + avail, p.y + h), ImageFit::Cover, t.radiusLg);
      ImGui::Dummy(ImVec2(avail, h));
      gap(16);
    }
  }

  if (!projectTasks.empty()) {
    // The progressBar layout, but it sits on the wallpaper: track and label use
    // the on-background colour (with its shadow) instead of glass text tokens.
    const std::string label =
        std::to_string(completedCount) + "/" + std::to_string(projectTasks.size()) + " tasks complete";
    TextStyle ls{11.5f, 600, t.onBgText, 1.5f};
    ls.tabular = true;
    ls.shadow = true;
    const float w = std::min(420.0f, avail);
    const float labelW = textSize(label, ls).x;
    const float rowH = lineBox(ls);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float trackW = std::max(0.0f, w - labelW - 8.0f);
    const float ty = p.y + (rowH - 6.0f) * 0.5f;
    dl->AddRectFilled(ImVec2(p.x, ty), ImVec2(p.x + trackW, ty + 6.0f), setAlpha(t.onBgText, 0.22f), 3.0f);
    const float shown = tween(ImGui::GetID("##overall"), overallPercent, 240, Ease::Spring);
    const float fillW = trackW * std::clamp(shown, 0.0f, 100.0f) / 100.0f;
    if (fillW > 0.5f) fillAccentSheen(dl, ImVec2(p.x, ty), ImVec2(p.x + std::max(fillW, 6.0f), ty + 6.0f), 3.0f);
    drawText(dl, ImVec2(p.x + trackW + 8.0f, p.y), label, ls);
    ImGui::Dummy(ImVec2(w, rowH));
    gap(20);
  }

  // Toolbar
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float rowH = 13.0f * 1.5f + 14 + 2;
    const float searchW = std::min(240.0f, avail);
    // Search: a sunken-glass field (the text input inside is borderless).
    const ImVec2 sq(p.x + searchW, p.y + rowH);
    dl->AddRectFilled(p, sq, t.inputBg, t.radiusMd);
    drawIcon(dl, IconId::Search, ImVec2(p.x + 11, p.y + (rowH - 14) * 0.5f), 14.0f, t.textTertiary);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 11 + 14 + 6, p.y + 1));
    rich::InputStyle is;
    is.fontSize = 13.0f;
    is.padding = ImVec2(0, 7);
    is.border = false;
    is.focusOutline = false;
    is.transparent = true;
    is.placeholder = "Search tasks\xE2\x80\xA6";
    is.width = searchW - 11 - 14 - 6 - 11;
    const rich::InputResult sr = rich::input("##search", &st.search, is);
    {
      const bool sh = ImGui::IsMouseHoveringRect(p, sq) && ImGui::IsWindowHovered();
      const float focusT = tween(ImGui::GetID("##search-focus"), sr.active ? 1.0f : 0.0f, 140, Ease::Ease);
      const float hoverT = tween(ImGui::GetID("##search-hover"), sh ? 1.0f : 0.0f, 140, Ease::Ease);
      ImU32 bc = detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT);
      bc = detail::lerpColor(bc, t.accentText, focusT);
      dl->AddRect(p, sq, bc, t.radiusMd, 1.0f);
      if (focusT > 0.01f)
        dl->AddRect(ImVec2(p.x - 2.5f, p.y - 2.5f), ImVec2(sq.x + 2.5f, sq.y + 2.5f), withAlpha(t.focusRing, focusT),
                    t.radiusMd + 2.5f, 3.0f);
    }
    float x = p.x + searchW + 10;
    rich::SelectStyle ss;
    const float selH = 12.5f * 1.5f + 14 + 2;
    ImGui::SetCursorScreenPos(ImVec2(x, p.y + (rowH - selH) * 0.5f));
    const std::vector<std::string> sorts{"Sort by\xE2\x80\xA6", "Priority", "Deadline", "Sprint"};
    rich::nativeSelect("##sort", &st.sortBy, sorts, ss);
    x += rich::nativeSelectWidth(sorts, ss) + 10;
    if (!sprintNumbers.empty()) {
      std::vector<std::string> items{"All sprints", "Backlog"};
      for (int n : sprintNumbers) items.push_back("Sprint " + std::to_string(n));
      int current = st.sprintFilterKind == 0 ? 0 : st.sprintFilterKind == 1 ? 1 : 0;
      if (st.sprintFilterKind == 2)
        for (size_t i = 0; i < sprintNumbers.size(); ++i)
          if (sprintNumbers[i] == st.sprintFilter) current = static_cast<int>(i) + 2;
      ImGui::SetCursorScreenPos(ImVec2(x, p.y + (rowH - selH) * 0.5f));
      if (rich::nativeSelect("##sprint", &current, items, ss)) {
        if (current <= 1) {
          st.sprintFilterKind = current;
        } else {
          st.sprintFilterKind = 2;
          st.sprintFilter = sprintNumbers[current - 2];
        }
      }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(avail, rowH));
    gap(14);
  }

  CategoryCallbacks cb;
  cb.onOpenTask = [&](const Task& task) { st.taskStack = {task.id}; };
  cb.onChangeTaskStatus = [](const std::string& id, TaskStatus s) { setTaskStatus(id, s); };

  if (!d.loading && cats.empty()) {
    emptyState("No categories yet", "Add a category to start organizing tasks.");
  } else {
    CardOptions co;
    co.padding = ImVec2(18, 4);
    co.lift = false;  // a whole-page container of rows, not a discrete item
    beginCard("##todo-list-card", co);
    for (size_t i = 0; i < cats.size(); ++i) {
      const Category& c = *cats[i];
      std::vector<const Task*> catTasks;
      for (const Task* task : visible)
        if (task->categoryId == c.id) catTasks.push_back(task);
      cb.onAddTask = [cid = c.id](const std::string& name) { createTask(cid, std::nullopt, blankTask(name)); };
      cb.onDeleteCategory = [cid = c.id] {
        st.deletingCategoryId = cid;
        st.deletingCategory = true;
      };
      categorySection(c, catTasks, i + 1 == cats.size(), cb);
    }
    endCard();
  }

  // Add a category
  gap(8);
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    rich::InputStyle is;
    is.fontSize = 13.0f;
    is.padding = ImVec2(10, 8);
    is.placeholder = "Add a category\xE2\x80\xA6";
    const ButtonOptions bo{ButtonVariant::Secondary, IconId::Plus, 14.0f};
    const ImVec2 bs = buttonSize("Add category##cat", bo);
    is.width = std::min(320.0f, avail - 8 - bs.x);
    if (st.refocusCategory) {
      ImGui::SetKeyboardFocusHere();
      st.refocusCategory = false;
    }
    const rich::InputResult r = rich::input("##new-category", &st.newCategoryName, is);
    const float ih = rich::inputHeight(is);
    ImGui::SetCursorScreenPos(ImVec2(p.x + is.width + 8, p.y + (ih - bs.y) * 0.5f));
    const bool clicked = button("Add category##cat", bo);
    if ((r.submitted || clicked) && !trim(st.newCategoryName).empty()) {
      CategoryFormInput in;
      in.name = trim(st.newCategoryName);
      createCategory(projectId, in);
      st.newCategoryName.clear();
      st.refocusCategory = r.submitted;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(avail, ih));
  }

  // TaskModal for the top of the stack.
  if (!st.taskStack.empty()) {
    const std::string currentId = st.taskStack.back();
    const Task* current = findTask(d, currentId);
    if (!current) {
      rich::ensureModalClosed("Edit task", ("task-modal-" + currentId).c_str());
      st.taskStack.pop_back();
    } else {
      const Task task = *current;
      std::vector<const Task*> subtasks;
      for (const auto& other : d.tasks)
        if (other.parentTaskId && *other.parentTaskId == task.id) subtasks.push_back(&other);
      const Task* parent = task.parentTaskId ? findTask(d, *task.parentTaskId) : nullptr;
      const TaskModalResult r = taskModal(task, proj, subtasks, parent, now);
      switch (r.action) {
        case TaskModalAction::Close:
          st.taskStack.pop_back();
          break;
        case TaskModalAction::GoToParent:
          if (task.parentTaskId) st.taskStack = {*task.parentTaskId};
          break;
        case TaskModalAction::OpenSubtask:
          st.taskStack.push_back(r.subtaskId);
          break;
        case TaskModalAction::Deleted:
          // onDelete pops the stack, then the modal's own onClose pops again.
          if (!st.taskStack.empty()) st.taskStack.pop_back();
          if (!st.taskStack.empty()) st.taskStack.pop_back();
          break;
        case TaskModalAction::None:
          break;
      }
    }
  }

  if (st.editingSettings) {
    ProjectFormInput values;
    const ProjectFormResult r = projectFormModal(&proj, &st.editingSettings, &values);
    if (r == ProjectFormResult::Submitted) updateProject(proj.id, values);
    if (r == ProjectFormResult::DeleteRequested) {
      st.editingSettings = false;
      rich::ensureModalClosed("Project settings", ("project-form-" + proj.id).c_str());
      st.deletingProject = true;
    }
  }

  if (rich::confirm("Delete this project?", "This deletes all of its categories and tasks. This can't be undone.",
                    &st.deletingProject) == rich::Confirm::Confirmed) {
    removeProject(proj.id);
    navigate("/todo");
  }

  if (rich::confirm("Delete this category?", "This deletes all tasks inside it. This can't be undone.",
                    &st.deletingCategory) == rich::Confirm::Confirmed) {
    removeCategory(st.deletingCategoryId);
    st.deletingCategoryId.clear();
  }
}

}  // namespace

SHIBA_SCREEN("todo", drawTodo);
SHIBA_SCREEN("project-detail", drawProjectDetail);

}  // namespace shiba::ui::todo
