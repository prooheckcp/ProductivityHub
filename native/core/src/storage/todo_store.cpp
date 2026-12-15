#include <algorithm>

#include "infra/text_util.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/recurrence.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/rows.hpp"
#include "storage/store_internal.hpp"

namespace shiba::core {
namespace {

std::string orDefault(const std::string& raw, const char* fallback) {
  std::string t = text::jsTrim(raw);
  return t.empty() ? std::string(fallback) : t;
}

template <class T, class Fn>
std::optional<T> mutate(Database& db, const Id& id, const char* label, Fn&& fn) {
  std::optional<T> out;
  db.transaction([&] {
    T item = rows::mustFindById<T>(db, id, label);
    fn(item);
    rows::update(db, item);
    out = item;
    db.notify(topics::kTodoChanged);
  });
  return out;
}

int64_t scalar(Database& db, const std::string& sql, const std::function<void(Statement&)>& binder) {
  auto st = db.prepare(sql);
  binder(st);
  st.step();
  return st.i64(0);
}

// A recurring task completing: record it and schedule the auto-reset.
void recordRecurringCompletion(Task& task, TimeMs now) {
  task.completionCount += 1;
  task.lastCompletedAt = now;
  task.nextDueAt = computeNextDueAt(*task.recurrence, now);
}

}  // namespace

namespace internal {

void checkTimerLinkedTasks(Database& db, const std::string& timerId, int64_t accumulatedMs) {
  auto tasks = rows::select<Task>(db, "WHERE linked_timer_id = ?1 ORDER BY seq",
                                  [&](Statement& st) { st.bind(1, timerId); });
  bool changed = false;
  for (auto& task : tasks) {
    if (task.timerTargetMs && task.status != TaskStatus::Finished && accumulatedMs >= *task.timerTargetMs) {
      const TimeMs now = nowMs();
      task.status = TaskStatus::Finished;
      task.statusChangedAt = now;
      task.updatedAt = now;
      // A recurring timer-linked task also records a completion and schedules its reset.
      if (task.recurrence) recordRecurringCompletion(task, now);
      rows::update(db, task);
      changed = true;
      addToCounter(db, AchievementCategory::Tasks, 1);
    }
  }
  if (changed) db.notify(topics::kTodoChanged);
}

}  // namespace internal

// ---- Projects ---------------------------------------------------------------------

std::vector<Project> listProjects(Database& db) {
  std::vector<Project> out;
  db.read([&] { out = rows::selectAll<Project>(db); });
  return out;
}

std::optional<Project> createProject(Database& db, const ProjectFormInput& input) {
  const TimeMs now = nowMs();
  Project p;
  p.id = newId();
  p.name = orDefault(input.name, "Untitled project");
  p.description = text::jsTrim(input.description);
  p.imagePath = input.imagePath;
  p.sprintSizeDays = input.sprintSizeDays;
  p.sprintStartDate = input.sprintStartDate;
  p.createdAt = now;
  p.updatedAt = now;
  std::optional<Project> out;
  db.transaction([&] {
    rows::insert(db, p);
    out = p;
    db.notify(topics::kTodoChanged);
  });
  return out;
}

std::optional<Project> updateProject(Database& db, const Id& id, const ProjectFormInput& patch) {
  return mutate<Project>(db, id, "Project", [&](Project& p) {
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) p.name = name;
    p.description = text::jsTrim(patch.description);
    p.imagePath = patch.imagePath;
    p.sprintSizeDays = patch.sprintSizeDays;
    p.sprintStartDate = patch.sprintStartDate;
    p.updatedAt = nowMs();
  });
}

bool deleteProject(Database& db, const Id& id) {
  return db.transaction([&] {
    auto st = db.prepare("DELETE FROM tasks WHERE category_id IN (SELECT id FROM categories WHERE project_id = ?1)");
    st.bind(1, id);
    st.run();
    auto st2 = db.prepare("DELETE FROM categories WHERE project_id = ?1");
    st2.bind(1, id);
    st2.run();
    rows::deleteById<Project>(db, id);
    db.notify(topics::kTodoChanged);
  });
}

// ---- Categories -------------------------------------------------------------------

std::vector<Category> listCategories(Database& db, const std::optional<Id>& projectId) {
  std::vector<Category> out;
  db.read([&] {
    if (projectId && !projectId->empty()) {
      out = rows::select<Category>(db, "WHERE project_id = ?1 ORDER BY seq",
                                   [&](Statement& st) { st.bind(1, *projectId); });
    } else {
      out = rows::selectAll<Category>(db);
    }
  });
  return out;
}

std::optional<Category> createCategory(Database& db, const Id& projectId, const CategoryFormInput& input) {
  std::optional<Category> out;
  db.transaction([&] {
    const TimeMs now = nowMs();
    Category c;
    c.id = newId();
    c.projectId = projectId;
    c.name = orDefault(input.name, "Untitled category");
    c.order = static_cast<int>(scalar(db, "SELECT COUNT(*) FROM categories WHERE project_id = ?1",
                                      [&](Statement& st) { st.bind(1, projectId); }));
    c.createdAt = now;
    c.updatedAt = now;
    rows::insert(db, c);
    out = c;
    db.notify(topics::kTodoChanged);
  });
  return out;
}

std::optional<Category> updateCategory(Database& db, const Id& id, const CategoryFormInput& patch) {
  return mutate<Category>(db, id, "Category", [&](Category& c) {
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) c.name = name;
    c.updatedAt = nowMs();
  });
}

bool deleteCategory(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<Category>(db, id);
    auto st = db.prepare("DELETE FROM tasks WHERE category_id = ?1");
    st.bind(1, id);
    st.run();
    db.notify(topics::kTodoChanged);
  });
}

// ---- Tasks ------------------------------------------------------------------------

std::vector<Task> listTasks(Database& db, const std::optional<Id>& categoryId) {
  std::vector<Task> out;
  db.read([&] {
    if (categoryId && !categoryId->empty()) {
      out = rows::select<Task>(db, "WHERE category_id = ?1 ORDER BY seq",
                               [&](Statement& st) { st.bind(1, *categoryId); });
    } else {
      out = rows::selectAll<Task>(db);
    }
  });
  return out;
}

std::optional<Task> createTask(Database& db, const Id& categoryId, const std::optional<Id>& parentTaskId,
                               const TaskFormInput& input) {
  std::optional<Task> out;
  db.transaction([&] {
    const TimeMs now = nowMs();
    Task t;
    t.id = newId();
    t.categoryId = categoryId;
    t.parentTaskId = parentTaskId;
    t.name = orDefault(input.name, "Untitled task");
    t.description = input.description;
    t.images = input.images;
    t.priority = input.priority;
    t.status = TaskStatus::Todo;
    t.deadline = input.deadline;
    t.estimatedMs = input.estimatedMs;
    t.sprintNumber = input.sprintNumber;
    t.linkedTimerId = input.linkedTimerId;
    t.timerTargetMs = input.timerTargetMs;
    if (isRecurrenceValid(input.recurrence)) t.recurrence = input.recurrence;
    t.order = static_cast<int>(scalar(db, "SELECT COUNT(*) FROM tasks WHERE category_id = ?1 AND parent_task_id IS ?2",
                                      [&](Statement& st) { st.bind(1, categoryId).bind(2, parentTaskId); }));
    t.createdAt = now;
    t.updatedAt = now;
    rows::insert(db, t);
    out = t;
    db.notify(topics::kTodoChanged);
  });
  return out;
}

std::optional<Task> updateTask(Database& db, const Id& id, const TaskFormInput& patch) {
  return mutate<Task>(db, id, "Task", [&](Task& t) {
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) t.name = name;
    t.description = patch.description;
    t.images = patch.images;
    t.priority = patch.priority;
    t.deadline = patch.deadline;
    t.estimatedMs = patch.estimatedMs;
    t.sprintNumber = patch.sprintNumber;
    t.linkedTimerId = patch.linkedTimerId;
    t.timerTargetMs = patch.timerTargetMs;
    std::optional<Recurrence> next;
    if (isRecurrenceValid(patch.recurrence)) next = patch.recurrence;
    // If recurrence was turned off, cancel any pending auto-reset.
    if (!next) t.nextDueAt.reset();
    t.recurrence = next;
    t.updatedAt = nowMs();
    if (!t.deadline) t.deadlineNotifiedAt.reset();
  });
}

bool deleteTask(Database& db, const Id& id) {
  return db.transaction([&] {
    // Cascade-delete subtasks (and their subtasks, arbitrary depth).
    auto st = db.prepare(
        "WITH RECURSIVE doomed(id) AS (SELECT ?1 UNION SELECT t.id FROM tasks t JOIN doomed d ON t.parent_task_id = d.id) "
        "DELETE FROM tasks WHERE id IN (SELECT id FROM doomed)");
    st.bind(1, id);
    st.run();
    db.notify(topics::kTodoChanged);
  });
}

std::optional<SetTaskStatusResult> setTaskStatus(Database& db, const Id& id, TaskStatus status) {
  std::optional<SetTaskStatusResult> out;
  db.transaction([&] {
    Task task = rows::mustFindById<Task>(db, id, "Task");
    const bool wasFinished = task.status == TaskStatus::Finished;
    const bool isFinished = status == TaskStatus::Finished;
    const bool changed = wasFinished != isFinished;
    const TimeMs now = nowMs();
    task.status = status;
    task.statusChangedAt = now;
    if (isFinished && task.runningSince) {
      task.accumulatedMs += std::max<int64_t>(0, now - *task.runningSince);
      task.runningSince.reset();
    }
    // Recurring tasks: completing one records a completion and schedules the
    // auto-reset (recurringTaskWatcher flips it back to 'todo' at nextDueAt).
    // Manually un-completing one cancels that pending reset.
    if (changed && task.recurrence) {
      if (isFinished) recordRecurringCompletion(task, now);
      else task.nextDueAt.reset();
    }
    task.updatedAt = now;
    rows::update(db, task);
    out = SetTaskStatusResult{task, changed};
    db.notify(topics::kTodoChanged);
  });
  return out;
}

std::optional<Task> resetRecurringTask(Database& db, const Id& id) {
  return mutate<Task>(db, id, "Task", [&](Task& t) {
    const TimeMs now = nowMs();
    t.status = TaskStatus::Todo;
    t.statusChangedAt = now;
    t.nextDueAt.reset();
    t.updatedAt = now;
  });
}

std::optional<Task> startTask(Database& db, const Id& id) {
  return mutate<Task>(db, id, "Task", [&](Task& t) {
    if (!t.runningSince) {
      t.runningSince = nowMs();
      t.updatedAt = *t.runningSince;
    }
  });
}

std::optional<Task> pauseTask(Database& db, const Id& id) {
  return mutate<Task>(db, id, "Task", [&](Task& t) {
    if (t.runningSince) {
      t.accumulatedMs += std::max<int64_t>(0, nowMs() - *t.runningSince);
      t.runningSince.reset();
    }
    t.updatedAt = nowMs();
  });
}

bool markTaskDeadlineNotified(Database& db, const Id& id) {
  return mutate<Task>(db, id, "Task", [&](Task& t) { t.deadlineNotifiedAt = nowMs(); }).has_value();
}

bool checkTimerLinkedTasks(Database& db, const Id& timerId, int64_t accumulatedMs) {
  return db.transaction([&] { internal::checkTimerLinkedTasks(db, timerId, accumulatedMs); });
}

bool restoreTodoData(Database& db, const std::vector<Project>& projects, const std::vector<Category>& categories,
                     const std::vector<Task>& tasks) {
  return db.transaction([&] {
    rows::replaceAll(db, projects);
    rows::replaceAll(db, categories);
    rows::replaceAll(db, tasks);
    db.notify(topics::kTodoChanged);
  });
}

}  // namespace shiba::core
