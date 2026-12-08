// Projects, categories and tasks (src/main/store/todo.ts). See timers.hpp for
// the conventions. Publishes topics::kTodoChanged.
//
// Caller side effects (main/ipc.ts 'todo:tasks:setStatus'): when
// setTaskStatus() reports `changed`, call recordTaskCompleted() if the new
// status is finished, otherwise recordTaskUncompleted().
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// ---- Projects
std::vector<Project> listProjects(Database& db);
std::optional<Project> createProject(Database& db, const ProjectFormInput& input);
std::optional<Project> updateProject(Database& db, const Id& id, const ProjectFormInput& patch);
// Also deletes the project's categories and their tasks.
bool deleteProject(Database& db, const Id& id);

// ---- Categories (projectId nullopt or empty = all)
std::vector<Category> listCategories(Database& db, const std::optional<Id>& projectId = std::nullopt);
std::optional<Category> createCategory(Database& db, const Id& projectId, const CategoryFormInput& input);
std::optional<Category> updateCategory(Database& db, const Id& id, const CategoryFormInput& patch);
// Also deletes the category's tasks.
bool deleteCategory(Database& db, const Id& id);

// ---- Tasks (categoryId nullopt or empty = all)
std::vector<Task> listTasks(Database& db, const std::optional<Id>& categoryId = std::nullopt);
std::optional<Task> createTask(Database& db, const Id& categoryId, const std::optional<Id>& parentTaskId,
                               const TaskFormInput& input);
std::optional<Task> updateTask(Database& db, const Id& id, const TaskFormInput& patch);
// Cascade-deletes subtasks at any depth.
bool deleteTask(Database& db, const Id& id);

struct SetTaskStatusResult {
  Task task;
  bool changed = false;  // crossed the finished/unfinished line
};
std::optional<SetTaskStatusResult> setTaskStatus(Database& db, const Id& id, TaskStatus status);

// recurringTaskWatcher: flip a completed recurring task back to 'todo'. Does not
// touch achievement counters. nullopt if the task is gone.
std::optional<Task> resetRecurringTask(Database& db, const Id& id);
std::optional<Task> startTask(Database& db, const Id& id);
std::optional<Task> pauseTask(Database& db, const Id& id);
bool markTaskDeadlineNotified(Database& db, const Id& id);

// Called whenever a timer's accumulatedMs changes: auto-finishes linked tasks
// whose target was reached (and records the completions as achievements).
bool checkTimerLinkedTasks(Database& db, const Id& timerId, int64_t accumulatedMs);

bool restoreTodoData(Database& db, const std::vector<Project>& projects, const std::vector<Category>& categories,
                     const std::vector<Task>& tasks);

}  // namespace shiba::core
