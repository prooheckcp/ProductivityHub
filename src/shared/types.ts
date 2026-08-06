import type { LanguageCode } from './languages'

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

/** The time-window breakdown shared by the app, timer and language detail views
 *  — see main/intervalDetail.ts, which produces all three. */
export type TimeDetail = {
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

export type AppDetailResult = TimeDetail & {
  appName: string
  appPath: string | null
  range: AppDetailRange
}

export type TimerDetailResult = TimeDetail & {
  timerId: string
  /** The timer's current name — not the historical one stored on old sessions. */
  name: string
  range: AppDetailRange
  /** True when the timer itself has been deleted and only its sessions remain. */
  deleted: boolean
}

export type LanguageDetailResult = TimeDetail & {
  language: string
  range: AppDetailRange
  /** How the in-range time for this language splits across projects. */
  byProject: CodeStatsEntry[]
  /** Share of windowMs that came from imported WakaTime history. */
  importedMs: number
}

// ---- Settings ----

export type FontChoice = 'system' | 'serif' | 'rounded' | 'mono' | 'comic' | 'arial'

export type AppSettings = {
  backgroundGradient: string
  font: FontChoice
  textColor: string | null
  launchAtLogin: boolean
  showTimerOverlay: boolean
  /** UI language. `null` means "follow the system language". */
  language: LanguageCode | null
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

// ---- Calendar ----

// Where a calendar/event lives. 'local' is app-only and works with no account
// at all; 'google' mirrors a row in one of the user's Google calendars.
export type CalendarSource = 'local' | 'google'

export type CalendarRecurrenceFreq = 'daily' | 'weekly' | 'monthly' | 'yearly'

// A deliberately small subset of RFC 5545 — enough to cover what people actually
// create by hand, and to round-trip through Google as an RRULE (see
// shared/calendarRecurrence.ts). Google's own recurring events never need this:
// they're fetched pre-expanded (singleEvents=true), one row per instance.
export type CalendarRecurrence = {
  freq: CalendarRecurrenceFreq
  /** Repeat every N periods. 1 = every day/week/month/year. */
  interval: number
  /** Weekly only: weekdays it repeats on (0=Sun..6=Sat). Empty = the start's own day. */
  daysOfWeek: number[]
  /** Stop after this many occurrences. 0 = no count limit. */
  count: number
  /** Stop after this timestamp. null = no end date. */
  untilMs: number | null
}

export type CalendarCollection = {
  id: string
  /** The Google calendar id (an email-shaped string) for synced calendars. */
  googleId: string | null
  name: string
  /** Palette key — see renderer features/calendar/calendarColors.ts. */
  color: string
  /** Whether its events are drawn on the grid. */
  visible: boolean
  /** Google calendars we only have reader access to can't be edited. */
  readOnly: boolean
  /** The account's primary Google calendar. */
  primary: boolean
  source: CalendarSource
  order: number
  createdAt: number
  updatedAt: number
}

export type CalendarEvent = {
  id: string
  /** The CalendarCollection this belongs to. */
  calendarId: string
  source: CalendarSource
  /** Google's event id, once the event exists upstream. */
  googleEventId: string | null
  /** For a Google instance, the id of the series it was expanded from. */
  recurringEventId: string | null
  title: string
  description: string
  location: string
  allDay: boolean
  startMs: number
  /** Exclusive end. For all-day events this is local midnight *after* the last day. */
  endMs: number
  /** null = one-off. Only meaningful for events this app expands itself. */
  recurrence: CalendarRecurrence | null
  /** Minutes before the start to fire a notification. Empty = no reminder. */
  reminderMinutes: number[]
  /** Overrides the calendar's color when set. */
  color: string | null
  /** To-Do tasks attached to this event. Local-only: Google has no field for it,
   *  and smuggling them into the description would corrupt it on round-trip. */
  taskIds: string[]
  /** A local edit that hasn't reached Google yet (offline, or the push failed). */
  pendingSync: boolean
  /** Google's `updated` timestamp, so a pull can skip rows that didn't change. */
  googleUpdatedAt: number | null
  /** Reminders already notified, as `${occurrenceStartMs}:${minutesBefore}`.
   *  Keyed by occurrence rather than by offset because a recurring event's 10am
   *  reminder has to fire again tomorrow — a per-event flag would fire once and
   *  then go quiet forever. Old entries are pruned as they age out. */
  firedReminders: string[]
  createdAt: number
  updatedAt: number
}

export type CalendarEventFormInput = {
  calendarId: string
  title: string
  description: string
  location: string
  allDay: boolean
  startMs: number
  endMs: number
  recurrence: CalendarRecurrence | null
  reminderMinutes: number[]
  color: string | null
  taskIds: string[]
}

/** Payload of an event reminder coming due, pushed from the main process. */
export type CalendarReminder = {
  eventId: string
  title: string
  /** Pre-formatted "In 10 min · 2:30 PM · Room 4" line. */
  detail: string
  startMs: number
  minutesBefore: number
}

export type GoogleCalendarStatus = 'disconnected' | 'connecting' | 'connected' | 'error'

export type GoogleCalendarState = {
  status: GoogleCalendarStatus
  /** The connected account's email address, when we know it. */
  account: string | null
  lastSyncedAt: number | null
  /** Set while a sync is in flight, so the UI can show a spinner. */
  syncingSince: number | null
  /** Error text for 'error', or a short progress note otherwise. */
  message: string | null
  /** Whether any OAuth client credentials are available to connect with. */
  configured: boolean
  /** True when the credentials came from the user rather than the build. */
  customCredentials: boolean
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
  /** The account that adopted this machine's guest data, if any. Guest data is
   * a single shared pool at `userData/data` — exactly one account may ever
   * claim it. Without this, every subsequent account logging in on this machine
   * inherited the same timers/sessions/achievements from that pool. */
  guestDataClaimedBy: string | null
}

// Public profile, mirrored from the Supabase `profiles` table.
export type Profile = {
  id: string
  username: string | null
  avatarUrl: string | null
  country: string | null
  /** ISO timestamp of when the welcome flow was completed, or null if it hasn't
   * been. Stored on the profile (not locally) so a second device doesn't
   * re-prompt someone who has already set everything up. */
  onboardedAt: string | null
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
  calendars: CalendarCollection[]
  calendarEvents: CalendarEvent[]
}
