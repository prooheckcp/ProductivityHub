#include "todo_data.hpp"

#include <algorithm>
#include <atomic>

#include "../../rich/files.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::todo {
namespace {

std::atomic<bool> g_stale{true};
TodoData g_data;

void subscribeOnce() {
  static bool done = false;
  if (done) return;
  done = true;
  auto& bus = core::EventBus::instance();
  auto mark = [](const nlohmann::json&) { g_stale = true; };
  bus.subscribe(core::topics::kTodoChanged, mark);
  bus.subscribe(core::topics::kTimersChanged, mark);
  bus.subscribe(core::topics::kIdentityChanged, mark);
}

}  // namespace

const TodoData& useTodo() {
  subscribeOnce();
  if (g_stale.exchange(false)) {
    if (auto db = app().db()) {
      g_data.projects = core::listProjects(*db);
      g_data.categories = core::listCategories(*db);
      g_data.tasks = core::listTasks(*db);
      g_data.timers = core::listTimers(*db);
    } else {
      g_data = TodoData{};
    }
    g_data.loading = false;
  }
  return g_data;
}

const Project* findProject(const TodoData& d, const std::string& id) {
  for (const auto& p : d.projects)
    if (p.id == id) return &p;
  return nullptr;
}

const Task* findTask(const TodoData& d, const std::string& id) {
  for (const auto& t : d.tasks)
    if (t.id == id) return &t;
  return nullptr;
}

std::optional<Project> createProject(const ProjectFormInput& input) {
  auto db = app().db();
  return db ? core::createProject(*db, input) : std::nullopt;
}

std::optional<Project> updateProject(const std::string& id, const ProjectFormInput& patch) {
  auto db = app().db();
  return db ? core::updateProject(*db, id, patch) : std::nullopt;
}

void removeProject(const std::string& id) {
  if (auto db = app().db()) core::deleteProject(*db, id);
}

std::optional<Category> createCategory(const std::string& projectId, const CategoryFormInput& input) {
  auto db = app().db();
  return db ? core::createCategory(*db, projectId, input) : std::nullopt;
}

void removeCategory(const std::string& id) {
  if (auto db = app().db()) core::deleteCategory(*db, id);
}

std::optional<Task> createTask(const std::string& categoryId, const std::optional<std::string>& parentTaskId,
                               const TaskFormInput& input) {
  auto db = app().db();
  return db ? core::createTask(*db, categoryId, parentTaskId, input) : std::nullopt;
}

std::optional<Task> updateTask(const std::string& id, const TaskFormInput& patch) {
  auto db = app().db();
  if (!db) return std::nullopt;
  const Task* existing = findTask(useTodo(), id);
  std::vector<std::string> before = existing ? existing->images : std::vector<std::string>{};
  auto updated = core::updateTask(*db, id, patch);
  for (const auto& path : before)
    if (std::find(patch.images.begin(), patch.images.end(), path) == patch.images.end()) rich::deleteImageIfExists(path);
  return updated;
}

void removeTask(const std::string& id) {
  auto db = app().db();
  if (!db) return;
  const Task* task = findTask(useTodo(), id);
  std::vector<std::string> images = task ? task->images : std::vector<std::string>{};
  core::deleteTask(*db, id);
  for (const auto& path : images) rich::deleteImageIfExists(path);
}

void setTaskStatus(const std::string& id, TaskStatus status) {
  auto db = app().db();
  if (!db) return;
  if (auto r = core::setTaskStatus(*db, id, status); r && r->changed) {
    if (status == TaskStatus::Finished) core::recordTaskCompleted(*db);
    else core::recordTaskUncompleted(*db);
  }
}

void startTask(const std::string& id) {
  if (auto db = app().db()) core::startTask(*db, id);
}

void pauseTask(const std::string& id) {
  if (auto db = app().db()) core::pauseTask(*db, id);
}

TaskFormInput blankTask(const std::string& name) {
  TaskFormInput in;
  in.name = name;
  in.priority = TaskPriority::Medium;
  return in;
}

TaskFormInput toInput(const Task& t) {
  TaskFormInput in;
  in.name = t.name;
  in.description = t.description;
  in.images = t.images;
  in.priority = t.priority;
  in.deadline = t.deadline;
  in.estimatedMs = t.estimatedMs;
  in.sprintNumber = t.sprintNumber;
  in.linkedTimerId = t.linkedTimerId;
  in.timerTargetMs = t.timerTargetMs;
  in.recurrence = t.recurrence;
  return in;
}

}  // namespace shiba::ui::todo
