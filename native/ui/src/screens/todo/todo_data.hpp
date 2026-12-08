// features/todo/useTodo.ts: the projects, categories and tasks cached for the
// UI thread, reloaded when the todo store publishes topics::kTodoChanged (the
// engine thread's recurring-task resets and timer-linked auto-finishes publish
// it too, so no polling). The actions are the IPC handlers of main/ipc.ts,
// including their side effects (image cleanup, achievement counters).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::todo {

struct TodoData {
  std::vector<Project> projects;
  std::vector<Category> categories;
  std::vector<Task> tasks;
  std::vector<Timer> timers;  // TimersContext: the linked-timer picker
  bool loading = true;
};

// The cached data, reloaded first if a change was published since the last call.
const TodoData& useTodo();

const Project* findProject(const TodoData& d, const std::string& id);
const Task* findTask(const TodoData& d, const std::string& id);

// ---- Projects
std::optional<Project> createProject(const ProjectFormInput& input);
std::optional<Project> updateProject(const std::string& id, const ProjectFormInput& patch);
void removeProject(const std::string& id);
// ---- Categories
std::optional<Category> createCategory(const std::string& projectId, const CategoryFormInput& input);
void removeCategory(const std::string& id);
// ---- Tasks
std::optional<Task> createTask(const std::string& categoryId, const std::optional<std::string>& parentTaskId,
                               const TaskFormInput& input);
// todo:tasks:update: also deletes photo files that were removed from the task.
std::optional<Task> updateTask(const std::string& id, const TaskFormInput& patch);
// todo:tasks:delete: also deletes the task's photos.
void removeTask(const std::string& id);
// todo:tasks:setStatus: records the completion / un-completion achievement.
void setTaskStatus(const std::string& id, TaskStatus status);
void startTask(const std::string& id);
void pauseTask(const std::string& id);

// BLANK_TASK with a name.
TaskFormInput blankTask(const std::string& name);
// The form input that reproduces a task (for patches that change one field).
TaskFormInput toInput(const Task& task);

}  // namespace shiba::ui::todo
