import type { AchievementDef, AchievementProgress, AchievementSummary } from './types'

const MIN_MS = 60 * 1000
const HOUR_MS = 60 * 60 * 1000

// Lifetime counters, independent of the current timers/tasks lists — deleting
// a timer or task later must not undo an already-earned achievement.
export const ACHIEVEMENT_DEFS: AchievementDef[] = [
  { id: 'timers-1', category: 'timers', threshold: 1, title: 'First Timer', description: 'Create your first timer.' },
  { id: 'timers-5', category: 'timers', threshold: 5, title: 'Timer Collector', description: 'Create 5 timers.' },
  { id: 'timers-15', category: 'timers', threshold: 15, title: 'Timer Hoarder', description: 'Create 15 timers.' },
  { id: 'timers-50', category: 'timers', threshold: 50, title: 'Timer Tycoon', description: 'Create 50 timers.' },
  {
    id: 'timerusage-10m',
    category: 'timerUsage',
    threshold: 10 * MIN_MS,
    title: 'Warming Up',
    description: 'Use a custom timer for 10 minutes.'
  },
  {
    id: 'timerusage-1h',
    category: 'timerUsage',
    threshold: HOUR_MS,
    title: 'Clocked In',
    description: 'Use a custom timer for 1 hour.'
  },
  {
    id: 'timerusage-10h',
    category: 'timerUsage',
    threshold: 10 * HOUR_MS,
    title: 'In The Zone',
    description: 'Use a custom timer for 10 hours.'
  },
  {
    id: 'timerusage-50h',
    category: 'timerUsage',
    threshold: 50 * HOUR_MS,
    title: 'Deep Work',
    description: 'Use a custom timer for 50 hours.'
  },
  {
    id: 'timerusage-100h',
    category: 'timerUsage',
    threshold: 100 * HOUR_MS,
    title: 'Time Lord',
    description: 'Use a custom timer for 100 hours.'
  },
  {
    id: 'timerusage-1000h',
    category: 'timerUsage',
    threshold: 1000 * HOUR_MS,
    title: 'Master Of Time',
    description: 'Use a custom timer for 1000 hours.'
  },
  { id: 'tasks-1', category: 'tasks', threshold: 1, title: 'First Step', description: 'Complete your first task.' },
  { id: 'tasks-5', category: 'tasks', threshold: 5, title: 'Warming Up', description: 'Complete 5 tasks.' },
  { id: 'tasks-10', category: 'tasks', threshold: 10, title: 'On A Roll', description: 'Complete 10 tasks.' },
  { id: 'tasks-25', category: 'tasks', threshold: 25, title: 'Task Crusher', description: 'Complete 25 tasks.' },
  { id: 'tasks-50', category: 'tasks', threshold: 50, title: 'Getting Things Done', description: 'Complete 50 tasks.' },
  { id: 'tasks-100', category: 'tasks', threshold: 100, title: 'Century', description: 'Complete 100 tasks.' },
  { id: 'tasks-200', category: 'tasks', threshold: 200, title: 'Unstoppable', description: 'Complete 200 tasks.' },
  { id: 'tasks-500', category: 'tasks', threshold: 500, title: 'Task Machine', description: 'Complete 500 tasks.' },
  { id: 'tasks-1000', category: 'tasks', threshold: 1000, title: 'Legendary', description: 'Complete 1000 tasks.' },
  { id: 'tasks-5000', category: 'tasks', threshold: 5000, title: 'Beyond Legendary', description: 'Complete 5000 tasks.' },
  {
    id: 'devtools-1h',
    category: 'devtools',
    threshold: HOUR_MS,
    title: 'Hello World',
    description: 'Spend 1 hour in developer tools.'
  },
  {
    id: 'devtools-5h',
    category: 'devtools',
    threshold: 5 * HOUR_MS,
    title: 'Debug Mode',
    description: 'Spend 5 hours in developer tools.'
  },
  {
    id: 'devtools-10h',
    category: 'devtools',
    threshold: 10 * HOUR_MS,
    title: 'Into The Code',
    description: 'Spend 10 hours in developer tools.'
  },
  {
    id: 'devtools-25h',
    category: 'devtools',
    threshold: 25 * HOUR_MS,
    title: 'Stack Overflow Regular',
    description: 'Spend 25 hours in developer tools.'
  },
  {
    id: 'devtools-50h',
    category: 'devtools',
    threshold: 50 * HOUR_MS,
    title: 'Keyboard Warrior',
    description: 'Spend 50 hours in developer tools.'
  },
  {
    id: 'devtools-100h',
    category: 'devtools',
    threshold: 100 * HOUR_MS,
    title: 'Compiler Whisperer',
    description: 'Spend 100 hours in developer tools.'
  },
  {
    id: 'devtools-250h',
    category: 'devtools',
    threshold: 250 * HOUR_MS,
    title: 'Living In The Terminal',
    description: 'Spend 250 hours in developer tools.'
  },
  {
    id: 'devtools-500h',
    category: 'devtools',
    threshold: 500 * HOUR_MS,
    title: 'One With The Machine',
    description: 'Spend 500 hours in developer tools.'
  },
  {
    id: 'coding-10m',
    category: 'coding',
    threshold: 10 * MIN_MS,
    title: 'First Commit',
    description: 'Spend 10 minutes actively typing code, tracked from your editor.'
  },
  {
    id: 'coding-1h',
    category: 'coding',
    threshold: HOUR_MS,
    title: 'Syntax Error',
    description: 'Spend 1 hour actively coding.'
  },
  {
    id: 'coding-10h',
    category: 'coding',
    threshold: 10 * HOUR_MS,
    title: 'Ships It',
    description: 'Spend 10 hours actively coding.'
  },
  {
    id: 'coding-50h',
    category: 'coding',
    threshold: 50 * HOUR_MS,
    title: 'Refactor King',
    description: 'Spend 50 hours actively coding.'
  },
  {
    id: 'coding-100h',
    category: 'coding',
    threshold: 100 * HOUR_MS,
    title: 'Senior Engineer',
    description: 'Spend 100 hours actively coding.'
  },
  {
    id: 'coding-500h',
    category: 'coding',
    threshold: 500 * HOUR_MS,
    title: 'Code Whisperer',
    description: 'Spend 500 hours actively coding.'
  },
  {
    id: 'coding-1000h',
    category: 'coding',
    threshold: 1000 * HOUR_MS,
    title: '10x Engineer',
    description: 'Spend 1000 hours actively coding.'
  },
  {
    id: 'games-1h',
    category: 'games',
    threshold: HOUR_MS,
    title: 'Player One',
    description: 'Spend 1 hour playing games.'
  },
  {
    id: 'games-10h',
    category: 'games',
    threshold: 10 * HOUR_MS,
    title: 'Casual Gamer',
    description: 'Spend 10 hours playing games.'
  },
  {
    id: 'games-25h',
    category: 'games',
    threshold: 25 * HOUR_MS,
    title: 'Grinding',
    description: 'Spend 25 hours playing games.'
  },
  {
    id: 'games-100h',
    category: 'games',
    threshold: 100 * HOUR_MS,
    title: 'Hardcore',
    description: 'Spend 100 hours playing games.'
  },
  {
    id: 'games-250h',
    category: 'games',
    threshold: 250 * HOUR_MS,
    title: 'Pro Gamer',
    description: 'Spend 250 hours playing games.'
  },
  {
    id: 'games-500h',
    category: 'games',
    threshold: 500 * HOUR_MS,
    title: 'Esports Ready',
    description: 'Spend 500 hours playing games.'
  },
  {
    id: 'games-1000h',
    category: 'games',
    threshold: 1000 * HOUR_MS,
    title: 'Touch Grass?',
    description: 'Spend 1000 hours playing games.'
  },
  {
    id: 'games-2000h',
    category: 'games',
    threshold: 2000 * HOUR_MS,
    title: 'Legendary Gamer',
    description: 'Spend 2000 hours playing games.'
  },
  { id: 'notes-1', category: 'notes', threshold: 1, title: 'First Note', description: 'Create your first note.' },
  { id: 'notes-5', category: 'notes', threshold: 5, title: 'Note Taker', description: 'Create 5 notes.' },
  { id: 'notes-10', category: 'notes', threshold: 10, title: 'Notebook', description: 'Create 10 notes.' },
  { id: 'notes-25', category: 'notes', threshold: 25, title: 'Scribe', description: 'Create 25 notes.' },
  { id: 'notes-50', category: 'notes', threshold: 50, title: 'Archivist', description: 'Create 50 notes.' },
  { id: 'notes-100', category: 'notes', threshold: 100, title: 'Librarian', description: 'Create 100 notes.' },
  { id: 'cells-1', category: 'noteCells', threshold: 1, title: 'Building Block', description: 'Add your first cell to a note.' },
  { id: 'cells-10', category: 'noteCells', threshold: 10, title: 'Block Party', description: 'Add 10 cells across your notes.' },
  { id: 'cells-25', category: 'noteCells', threshold: 25, title: 'Stacking Up', description: 'Add 25 cells across your notes.' },
  { id: 'cells-50', category: 'noteCells', threshold: 50, title: 'Well Structured', description: 'Add 50 cells across your notes.' },
  { id: 'cells-100', category: 'noteCells', threshold: 100, title: 'Content Machine', description: 'Add 100 cells across your notes.' },
  { id: 'cells-250', category: 'noteCells', threshold: 250, title: 'Master Builder', description: 'Add 250 cells across your notes.' },
  { id: 'cells-500', category: 'noteCells', threshold: 500, title: 'Architect', description: 'Add 500 cells across your notes.' }
]

function currentFor(progress: AchievementProgress, category: AchievementDef['category']): number {
  // Coalesce to 0: a progress object stored before a field existed (e.g. an
  // older save with no `gamingMs`) would otherwise yield undefined -> NaN.
  if (category === 'timers') return progress.timersCreated ?? 0
  if (category === 'tasks') return progress.tasksCompleted ?? 0
  if (category === 'timerUsage') return progress.timerUsageMs ?? 0
  if (category === 'coding') return progress.codingMs ?? 0
  if (category === 'notes') return progress.notesCreated ?? 0
  if (category === 'noteCells') return progress.noteCellsCreated ?? 0
  if (category === 'games') return progress.gamingMs ?? 0
  return progress.devToolsMs ?? 0
}

export function describeAchievements(progress: AchievementProgress): AchievementSummary[] {
  return ACHIEVEMENT_DEFS.map((def) => {
    const current = currentFor(progress, def.category)
    return {
      id: def.id,
      title: def.title,
      description: def.description,
      category: def.category,
      threshold: def.threshold,
      current,
      progress: Math.min(1, current / def.threshold),
      unlockedAt: progress.unlocked[def.id] ?? null
    }
  })
}
