#include "shiba/core/achievements.hpp"

#include <algorithm>

namespace shiba::core {
namespace {
constexpr int64_t kMinMs = 60 * 1000;
constexpr int64_t kHourMs = 60 * 60 * 1000;
using C = AchievementCategory;
}  // namespace

const std::vector<AchievementDef>& achievementDefs() {
  static const std::vector<AchievementDef> kDefs = {
      {"timers-1", C::Timers, 1, "First Timer", "Create your first timer."},
      {"timers-5", C::Timers, 5, "Timer Collector", "Create 5 timers."},
      {"timers-15", C::Timers, 15, "Timer Hoarder", "Create 15 timers."},
      {"timers-50", C::Timers, 50, "Timer Tycoon", "Create 50 timers."},
      {"timerusage-10m", C::TimerUsage, 10 * kMinMs, "Warming Up", "Use a custom timer for 10 minutes."},
      {"timerusage-1h", C::TimerUsage, kHourMs, "Clocked In", "Use a custom timer for 1 hour."},
      {"timerusage-10h", C::TimerUsage, 10 * kHourMs, "In The Zone", "Use a custom timer for 10 hours."},
      {"timerusage-50h", C::TimerUsage, 50 * kHourMs, "Deep Work", "Use a custom timer for 50 hours."},
      {"timerusage-100h", C::TimerUsage, 100 * kHourMs, "Time Lord", "Use a custom timer for 100 hours."},
      {"timerusage-1000h", C::TimerUsage, 1000 * kHourMs, "Master Of Time", "Use a custom timer for 1000 hours."},
      {"tasks-1", C::Tasks, 1, "First Step", "Complete your first task."},
      {"tasks-5", C::Tasks, 5, "Warming Up", "Complete 5 tasks."},
      {"tasks-10", C::Tasks, 10, "On A Roll", "Complete 10 tasks."},
      {"tasks-25", C::Tasks, 25, "Task Crusher", "Complete 25 tasks."},
      {"tasks-50", C::Tasks, 50, "Getting Things Done", "Complete 50 tasks."},
      {"tasks-100", C::Tasks, 100, "Century", "Complete 100 tasks."},
      {"tasks-200", C::Tasks, 200, "Unstoppable", "Complete 200 tasks."},
      {"tasks-500", C::Tasks, 500, "Task Machine", "Complete 500 tasks."},
      {"tasks-1000", C::Tasks, 1000, "Legendary", "Complete 1000 tasks."},
      {"tasks-5000", C::Tasks, 5000, "Beyond Legendary", "Complete 5000 tasks."},
      {"devtools-1h", C::Devtools, kHourMs, "Hello World", "Spend 1 hour in developer tools."},
      {"devtools-5h", C::Devtools, 5 * kHourMs, "Debug Mode", "Spend 5 hours in developer tools."},
      {"devtools-10h", C::Devtools, 10 * kHourMs, "Into The Code", "Spend 10 hours in developer tools."},
      {"devtools-25h", C::Devtools, 25 * kHourMs, "Stack Overflow Regular", "Spend 25 hours in developer tools."},
      {"devtools-50h", C::Devtools, 50 * kHourMs, "Keyboard Warrior", "Spend 50 hours in developer tools."},
      {"devtools-100h", C::Devtools, 100 * kHourMs, "Compiler Whisperer", "Spend 100 hours in developer tools."},
      {"devtools-250h", C::Devtools, 250 * kHourMs, "Living In The Terminal", "Spend 250 hours in developer tools."},
      {"devtools-500h", C::Devtools, 500 * kHourMs, "One With The Machine", "Spend 500 hours in developer tools."},
      {"coding-10m", C::Coding, 10 * kMinMs, "First Commit",
       "Spend 10 minutes actively typing code, tracked from your editor."},
      {"coding-1h", C::Coding, kHourMs, "Syntax Error", "Spend 1 hour actively coding."},
      {"coding-10h", C::Coding, 10 * kHourMs, "Ships It", "Spend 10 hours actively coding."},
      {"coding-50h", C::Coding, 50 * kHourMs, "Refactor King", "Spend 50 hours actively coding."},
      {"coding-100h", C::Coding, 100 * kHourMs, "Senior Engineer", "Spend 100 hours actively coding."},
      {"coding-500h", C::Coding, 500 * kHourMs, "Code Whisperer", "Spend 500 hours actively coding."},
      {"coding-1000h", C::Coding, 1000 * kHourMs, "10x Engineer", "Spend 1000 hours actively coding."},
      {"games-1h", C::Games, kHourMs, "Player One", "Spend 1 hour playing games."},
      {"games-10h", C::Games, 10 * kHourMs, "Casual Gamer", "Spend 10 hours playing games."},
      {"games-25h", C::Games, 25 * kHourMs, "Grinding", "Spend 25 hours playing games."},
      {"games-100h", C::Games, 100 * kHourMs, "Hardcore", "Spend 100 hours playing games."},
      {"games-250h", C::Games, 250 * kHourMs, "Pro Gamer", "Spend 250 hours playing games."},
      {"games-500h", C::Games, 500 * kHourMs, "Esports Ready", "Spend 500 hours playing games."},
      {"games-1000h", C::Games, 1000 * kHourMs, "Touch Grass?", "Spend 1000 hours playing games."},
      {"games-2000h", C::Games, 2000 * kHourMs, "Legendary Gamer", "Spend 2000 hours playing games."},
      {"notes-1", C::Notes, 1, "First Note", "Create your first note."},
      {"notes-5", C::Notes, 5, "Note Taker", "Create 5 notes."},
      {"notes-10", C::Notes, 10, "Notebook", "Create 10 notes."},
      {"notes-25", C::Notes, 25, "Scribe", "Create 25 notes."},
      {"notes-50", C::Notes, 50, "Archivist", "Create 50 notes."},
      {"notes-100", C::Notes, 100, "Librarian", "Create 100 notes."},
      {"cells-1", C::NoteCells, 1, "Building Block", "Add your first cell to a note."},
      {"cells-10", C::NoteCells, 10, "Block Party", "Add 10 cells across your notes."},
      {"cells-25", C::NoteCells, 25, "Stacking Up", "Add 25 cells across your notes."},
      {"cells-50", C::NoteCells, 50, "Well Structured", "Add 50 cells across your notes."},
      {"cells-100", C::NoteCells, 100, "Content Machine", "Add 100 cells across your notes."},
      {"cells-250", C::NoteCells, 250, "Master Builder", "Add 250 cells across your notes."},
      {"cells-500", C::NoteCells, 500, "Architect", "Add 500 cells across your notes."},
  };
  return kDefs;
}

int64_t achievementCurrentFor(const AchievementProgress& p, AchievementCategory category) {
  switch (category) {
    case C::Timers: return p.timersCreated;
    case C::Tasks: return p.tasksCompleted;
    case C::TimerUsage: return p.timerUsageMs;
    case C::Coding: return p.codingMs;
    case C::Notes: return p.notesCreated;
    case C::NoteCells: return p.noteCellsCreated;
    case C::Games: return p.gamingMs;
    case C::Devtools: break;
  }
  return p.devToolsMs;
}

std::vector<AchievementSummary> describeAchievements(const AchievementProgress& progress) {
  std::vector<AchievementSummary> out;
  out.reserve(achievementDefs().size());
  for (const auto& def : achievementDefs()) {
    AchievementSummary s;
    s.id = def.id;
    s.title = def.title;
    s.description = def.description;
    s.category = def.category;
    s.threshold = def.threshold;
    s.current = achievementCurrentFor(progress, def.category);
    s.progress = std::min(1.0, static_cast<double>(s.current) / static_cast<double>(def.threshold));
    auto it = progress.unlocked.find(def.id);
    if (it != progress.unlocked.end()) s.unlockedAt = it->second;
    out.push_back(std::move(s));
  }
  return out;
}

}  // namespace shiba::core
