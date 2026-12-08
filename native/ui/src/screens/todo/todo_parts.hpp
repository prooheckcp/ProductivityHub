// The to-do feature components (features/todo/*), as immediate-mode functions.
#pragma once

#include <imgui.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::todo {

// ---- sprintMath.ts
bool hasSprintConfig(const Project& project);
std::optional<int> currentSprintNumber(const Project& project, TimeMs now);
std::string formatSprintLabel(const Project& project, int sprintNumber);

// ---- taskStatus.ts / PriorityBadge.tsx
extern const TaskStatus kStatuses[4];
const char* statusLabel(TaskStatus s);
extern const TaskPriority kPriorities[4];
const char* priorityLabel(TaskPriority p);
ImU32 priorityColor(TaskPriority p);  // the dot / ring colour

// PriorityBadge at an absolute position; returns its size.
ImVec2 priorityBadgeSize(TaskPriority p);
void drawPriorityBadge(ImDrawList* dl, ImVec2 pos, TaskPriority p);

// TaskStatusControl: the 19px circle at the cursor plus its menu. Returns the
// chosen status when the user picks one.
std::optional<TaskStatus> taskStatusControl(const char* id, TaskPriority priority, TaskStatus status);

// ProgressBar limited to `width` (the max-width wrappers in the CSS).
void progressBarWidth(float percent, const std::string& label, float width, const char* id);

// ---- CategorySection (with TaskTree / TaskRow inside)
struct CategoryCallbacks {
  std::function<void(const Task&)> onOpenTask;
  std::function<void(const std::string& id, TaskStatus)> onChangeTaskStatus;
  std::function<void(const std::string& name)> onAddTask;
  std::function<void()> onDeleteCategory;
};
// `isLast`: .category-group:last-child has no bottom border.
void categorySection(const Category& category, const std::vector<const Task*>& tasks, bool isLast,
                     const CategoryCallbacks& cb);

// ---- ProjectCard: the card at `pos` with the given size; returns 1 for open, 2 for edit.
float projectCardHeight(const Project& project, float width);
int projectCard(const Project& project, const std::vector<const Task*>& tasks, float width, float height);

// ---- ProjectFormModal
enum class ProjectFormResult { None, Closed, Submitted, DeleteRequested };
// Draws the modal while *open. `initial` null = "New project". On Submitted the
// values are in *out. `drawOnTop` runs inside the modal (nested confirm dialogs).
ProjectFormResult projectFormModal(const Project* initial, bool* open, ProjectFormInput* out,
                                   const std::function<void()>& drawOnTop = nullptr);

// ---- TaskModal
enum class TaskModalAction { None, Close, GoToParent, OpenSubtask, Deleted };
struct TaskModalResult {
  TaskModalAction action = TaskModalAction::None;
  std::string subtaskId;
};
TaskModalResult taskModal(const Task& task, const Project& project, const std::vector<const Task*>& subtasks,
                          const Task* parentTask, TimeMs now);

// ---- Form parts used by TaskModal
// MarkdownField: Write / Preview tabs. `previewing` is the component state.
bool markdownField(const char* id, std::string* value, const char* placeholder, bool* previewing, float width);
// ImageGallery: photo thumbnails with remove buttons and an add tile.
bool imageGallery(const char* id, std::vector<std::string>* images, float width);
// RecurrenceField
bool recurrenceField(const char* id, std::optional<Recurrence>* value, int completionCount, float width);

}  // namespace shiba::ui::todo
