export type Timer = {
  id: string
  name: string
  description: string
  imagePath: string | null
  createdAt: number
  updatedAt: number
  accumulatedMs: number
  runningSince: number | null
  lastResetAt: number | null
}

export type TimerSession = {
  id: string
  timerId: string
  timerName: string
  startedAt: number
  endedAt: number
  durationMs: number
}

export type AppUsageSession = {
  id: string
  appName: string
  appPath: string | null
  startedAt: number
  endedAt: number
  durationMs: number
}

// ---- Coding activity (VS Code extension) ----

export type CodingSession = {
  id: string
  filePath: string
  fileName: string
  projectName: string | null
  language: string
  startedAt: number
  endedAt: number
  durationMs: number
}

export type CodeStatsEntry = {
  key: string
  label: string
  ms: number
  /** Only set on per-project file breakdown entries. */
  language?: string
}

export type CodeStatsResult = {
  totalMs: number
  byLanguage: CodeStatsEntry[]
  byProject: CodeStatsEntry[]
  /** Per-project file breakdown, keyed by the same key as byProject's entries.
   * Live tracking only — imported history has no file attribution. */
  byProjectFile: Record<string, CodeStatsEntry[]>
  /** How much of totalMs came from imported history, so the UI can say so. */
  importedMs: number
}

// ---- Imported coding history (WakaTime) ----

// Day-granularity, because that's all a WakaTime daily dump carries: no files,
// no projects, no start times. Stored apart from CodingSession so the ~1/min
// rewrite of coding-sessions.json never has to carry years of history.
export type ImportedCodingDay = {
  /** 'YYYY-MM-DD' in the user's WakaTime timezone. */
  date: string
  /** Canonical language name (already run through resolveWakaTimeLanguage). */
  language: string
  ms: number
}

export type WakaTimeImportSummary = {
  /** Days imported (only those strictly before the cutoff). */
  days: number
  totalMs: number
  /** Time in languages we don't track, reported so the UI can account for it. */
  skippedMs: number
  /** 'YYYY-MM-DD' — nothing on or after this date was imported. */
  cutoffDate: string
  importedAt: number
  topLanguages: { language: string; ms: number }[]
}

export type WakaTimeImportState =
  | { status: 'idle' }
  | { status: 'pending'; dumpId: string | null; startedAt: number; percent: number }
  | { status: 'done'; summary: WakaTimeImportSummary }
  | { status: 'error'; message: string }

export type CodeTrackerStatus = {
  port: number
  current: { fileName: string; language: string; startedAt: number } | null
  lastHeartbeatAt: number | null
}

export type TimerFormInput = {
  name: string
  description: string
  imagePath: string | null
}

export type StatsRangeKey = '1d' | '7d' | '30d' | 'all' | 'custom'

export type StatsEntry = {
  key: string
  label: string
  ms: number
  appPath?: string | null
  category?: string | null
}

export type StatsQuery = {
  range: StatsRangeKey
  startMs?: number
  endMs?: number
  category?: string | null
}

export type StatsResult = {
  range: StatsRangeKey
  timers: StatsEntry[]
  apps: StatsEntry[]
  appsAllTime: StatsEntry[]
  categories: StatsEntry[]
  categorySupport: boolean
  availableCategories: string[]
}

// ---- Per-app detail (time-window breakdown) ----

export type AppDetailRange = 'today' | 'week' | 'month' | 'year' | 'all'

export type AppDetailQuery = {
  appName: string
  range: AppDetailRange
}

// ---- To-Do stats (completed tasks over a range) ----

export type TodoStatsEntry = {
  key: string
  label: string
  count: number
}

export type TodoStatsResult = {
  totalCompleted: number
  byProject: TodoStatsEntry[]
}

export type AppDetailBucket = {
  key: string
  label: string
  ms: number
}

export type AppDetailResult = {
  appName: string
  appPath: string | null
  range: AppDetailRange
  /** All-time total, regardless of the selected range. */
  totalMs: number
  /** Time tracked within the selected range. */
  windowMs: number
  /** Average per sub-unit within the range (see averageUnit). */
  averageMs: number
  /** Sub-unit the average is measured over: 'hour' | 'day' | 'month'. */
  averageUnit: string
  /** Breakdown buckets appropriate to the range, in chronological order. */
  breakdown: AppDetailBucket[]
  breakdownTitle: string
}

// ---- Settings ----

export type FontChoice = 'system' | 'serif' | 'rounded' | 'mono' | 'comic' | 'arial'

export type AppSettings = {
  backgroundGradient: string
  font: FontChoice
  textColor: string | null
  launchAtLogin: boolean
  showTimerOverlay: boolean
}

// ---- To-Do ----

export type Project = {
  id: string
  name: string
  description: string
  imagePath: string | null
  sprintSizeDays: number | null
  sprintStartDate: number | null
  createdAt: number
  updatedAt: number
}

export type ProjectFormInput = {
  name: string
  description: string
  imagePath: string | null
  sprintSizeDays: number | null
  sprintStartDate: number | null
}

export type Category = {
  id: string
  projectId: string
  name: string
  order: number
  createdAt: number
  updatedAt: number
}

export type CategoryFormInput = {
  name: string
}

export type TaskPriority = 'low' | 'medium' | 'high' | 'urgent'

export type TaskStatus = 'todo' | 'in_progress' | 'under_review' | 'finished'

// How often a recurring task repeats. 'custom' repeats on specific days chosen
// via the calendar (either weekdays, or days-of-month) — see calendarMode.
export type RecurrenceMode = 'daily' | 'weekly' | 'biweekly' | 'monthly' | 'custom'

// Which face of the custom calendar is used: 'week' → pick weekdays (0=Sun..6=Sat),
// 'month' → pick days-of-month (1..31).
export type RecurrenceCalendarMode = 'week' | 'month'

export type Recurrence = {
  mode: RecurrenceMode
  calendarMode: RecurrenceCalendarMode
  /** For custom 'week' mode: weekdays it repeats on (0=Sun..6=Sat). */
  daysOfWeek: number[]
  /** For custom 'month' mode: days-of-month it repeats on (1..31). */
  daysOfMonth: number[]
}

export type Task = {
  id: string
  categoryId: string
  parentTaskId: string | null
  name: string
  description: string
  images: string[]
  priority: TaskPriority
  status: TaskStatus
  statusChangedAt: number | null
  deadline: number | null
  estimatedMs: number | null
  accumulatedMs: number
  runningSince: number | null
  deadlineNotifiedAt: number | null
  sprintNumber: number | null
  linkedTimerId: string | null
  timerTargetMs: number | null
  /** null = not recurring. When set, completing the task auto-resets it later. */
  recurrence: Recurrence | null
  /** Lifetime count of how many times this recurring task has been completed. */
  completionCount: number
  /** When the recurring task was last marked complete. */
  lastCompletedAt: number | null
  /** When a completed recurring task should reset back to 'todo' (with tolerance). */
  nextDueAt: number | null
  order: number
  createdAt: number
  updatedAt: number
}

export type TaskFormInput = {
  name: string
  description: string
  images: string[]
  priority: TaskPriority
  deadline: number | null
  estimatedMs: number | null
  sprintNumber: number | null
  linkedTimerId: string | null
  timerTargetMs: number | null
  recurrence: Recurrence | null
}

// ---- Alarms & Countdown Timers ----

export type AlarmRepeat = 'once' | 'weekly'

export type Alarm = {
  id: string
  name: string
  hour: number
  minute: number
  repeat: AlarmRepeat
  /** 0 = Sunday .. 6 = Saturday. For 'weekly', the days it repeats on. For
   *  'once', an optional target day (empty = next occurrence of this time). */
  daysOfWeek: number[]
  enabled: boolean
  lastTriggeredAt: number | null
  createdAt: number
  updatedAt: number
}

export type AlarmFormInput = {
  name: string
  hour: number
  minute: number
  repeat: AlarmRepeat
  daysOfWeek: number[]
  enabled: boolean
}

export type CountdownTimerStatus = 'idle' | 'running' | 'paused' | 'finished'

export type CountdownTimer = {
  id: string
  name: string
  durationMs: number
  remainingMs: number
  status: CountdownTimerStatus
  endsAt: number | null
  createdAt: number
  updatedAt: number
}

export type CountdownTimerFormInput = {
  name: string
  durationMs: number
}

// ---- Achievements ----

export type AchievementCategory =
  | 'timers'
  | 'tasks'
  | 'devtools'
  | 'timerUsage'
  | 'coding'
  | 'notes'
  | 'noteCells'
  | 'games'

export type AchievementDef = {
  id: string
  category: AchievementCategory
  threshold: number
  title: string
  description: string
}

export type AchievementProgress = {
  timersCreated: number
  tasksCompleted: number
  devToolsMs: number
  timerUsageMs: number
  codingMs: number
  notesCreated: number
  noteCellsCreated: number
  gamingMs: number
  unlocked: Record<string, number>
}

export type AchievementSummary = {
  id: string
  title: string
  description: string
  category: AchievementCategory
  threshold: number
  current: number
  progress: number
  unlockedAt: number | null
}

// ---- Home ----

export type RecentProjectLink = {
  projectId: string
  projectName: string
  taskName: string
  completedAt: number
}

export type RecentNoteLink = {
  id: string
  title: string
  updatedAt: number
}

export type HomeSummary = {
  timerMsToday: number
  appMsToday: number
  tasksCompletedToday: number
  recentTimers: Timer[]
  recentProject: RecentProjectLink | null
  recentNotes: RecentNoteLink[]
  recentAchievements: AchievementSummary[]
  closeAchievements: AchievementSummary[]
}

// ---- Notes ----

export type DrawingStroke = {
  color: string
  size: number
  points: number[] // flattened x,y pairs
}

export type NoteBlock =
  | { id: string; type: 'markdown'; text: string }
  | { id: string; type: 'table'; rows: string[][] } // rows[0] is the header row
  | { id: string; type: 'image'; path: string }
  | { id: string; type: 'pdf'; name: string; path: string }
  | { id: string; type: 'audio'; name: string; path: string }
  | { id: string; type: 'drawing'; strokes: DrawingStroke[]; height: number }

export type NoteGroup = {
  id: string
  name: string
  color: string | null
  order: number
  createdAt: number
  updatedAt: number
}

export type Note = {
  id: string
  title: string
  color: string | null
  groupId: string | null // null = ungrouped
  order: number // within its group (or the ungrouped section)
  blocks: NoteBlock[]
  createdAt: number
  updatedAt: number
}

export type NoteFormInput = {
  title: string
  color: string | null
  groupId: string | null
  blocks: NoteBlock[]
}

export type NoteGroupFormInput = {
  name: string
  color: string | null
}

export type NoteFileKind = 'image' | 'pdf' | 'audio' | 'other'

// A file living in the notes tree: either loose in a group (parentNoteId null)
// or nested under a specific note (parentNoteId set).
export type NoteFile = {
  id: string
  name: string
  path: string
  kind: NoteFileKind
  groupId: string | null
  parentNoteId: string | null
  order: number
  createdAt: number
  updatedAt: number
}

export type NoteFileFormInput = {
  name: string
  path: string
  kind: NoteFileKind
  groupId: string | null
  parentNoteId: string | null
}

// ---- Export/Import ----

// ---- Auth / identity ----

export type AuthMode = 'guest' | 'account'

export type AuthState = {
  mode: AuthMode
  userId: string | null
  skipLogin: boolean
}

// Public profile, mirrored from the Supabase `profiles` table.
export type Profile = {
  id: string
  username: string | null
  avatarUrl: string | null
  country: string | null
}

// ---- Leaderboards ----

export type LeaderboardPeriod = 'all' | 'daily' | 'weekly'

export type LeaderboardEntry = {
  userId: string
  username: string | null
  avatarUrl: string | null
  country: string | null
  ms: number
  rank: number
}

export type DataBundle = {
  exportedAt: number
  settings: AppSettings
  timers: Timer[]
  timerSessions: TimerSession[]
  appUsageSessions: AppUsageSession[]
  projects: Project[]
  categories: Category[]
  tasks: Task[]
  achievements: AchievementProgress
  alarms: Alarm[]
  countdownTimers: CountdownTimer[]
  codingSessions: CodingSession[]
  importedCodingDays: ImportedCodingDay[]
  notes: Note[]
  noteGroups: NoteGroup[]
  noteFiles: NoteFile[]
}
