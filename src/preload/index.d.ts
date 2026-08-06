import { ElectronAPI } from '@electron-toolkit/preload'
import type {
  AchievementDef,
  AchievementProgress,
  Alarm,
  AlarmFormInput,
  AppDetailRange,
  AppDetailResult,
  AppSettings,
  AuthMode,
  AuthState,
  CalendarCollection,
  CalendarEvent,
  CalendarEventFormInput,
  CalendarReminder,
  DataBundle,
  Category,
  CategoryFormInput,
  CodeStatsResult,
  CodeTrackerStatus,
  CountdownTimer,
  CountdownTimerFormInput,
  GoogleCalendarState,
  HomeSummary,
  ImportedCodingDay,
  LanguageDetailResult,
  Note,
  NoteFile,
  NoteFileFormInput,
  NoteFormInput,
  NoteGroup,
  NoteGroupFormInput,
  Project,
  ProjectFormInput,
  StatsQuery,
  StatsResult,
  Task,
  TaskFormInput,
  TaskStatus,
  Timer,
  TimerDetailResult,
  TimerFormInput,
  TodoStatsResult,
  WakaTimeImportState,
  WakaTimeImportSummary
} from '../shared/types'

export type Api = {
  overlay: {
    setInteracting: (interacting: boolean) => void
    setIgnoreMouse: (ignore: boolean) => void
    resize: (height: number) => void
    pins: {
      list: () => Promise<string[]>
      set: (key: string, pinned: boolean) => Promise<string[]>
    }
    onPinsChanged: (callback: () => void) => () => void
    openTimer: (kind: 'timer' | 'countdown', id: string) => Promise<void>
    onOpenTimer: (callback: (kind: 'timer' | 'countdown', id: string) => void) => () => void
  }
  timers: {
    list: () => Promise<Timer[]>
    create: (input: TimerFormInput) => Promise<Timer>
    update: (id: string, patch: TimerFormInput) => Promise<Timer>
    remove: (id: string) => Promise<void>
    start: (id: string) => Promise<Timer>
    pause: (id: string) => Promise<Timer>
    reset: (id: string) => Promise<Timer>
    setManualTime: (id: string, ms: number) => Promise<Timer>
  }
  images: {
    save: (fileName: string, data: Uint8Array) => Promise<string>
    delete: (path: string) => Promise<void>
    copy: (path: string) => Promise<string>
  }
  attachments: {
    save: (fileName: string, data: Uint8Array) => Promise<string>
    delete: (path: string) => Promise<void>
    open: (path: string) => Promise<string>
    copy: (path: string) => Promise<string>
  }
  stats: {
    get: (query: StatsQuery) => Promise<StatsResult>
    getTodo: (query: StatsQuery) => Promise<TodoStatsResult>
    getCode: (query: StatsQuery) => Promise<CodeStatsResult>
    getAppDetail: (appName: string, range: AppDetailRange) => Promise<AppDetailResult>
    getTimerDetail: (timerId: string, range: AppDetailRange) => Promise<TimerDetailResult>
    getLanguageDetail: (language: string, range: AppDetailRange) => Promise<LanguageDetailResult>
  }
  code: {
    getStatus: () => Promise<CodeTrackerStatus>
    resetStats: () => Promise<void>
  }
  wakatime: {
    getState: () => Promise<WakaTimeImportState>
    firstTrackedDate: () => Promise<string>
    beginImport: (apiKey: string) => Promise<void>
    updateProgress: (dumpId: string | null, percent: number) => Promise<void>
    saveImport: (days: ImportedCodingDay[], summary: WakaTimeImportSummary) => Promise<void>
    fail: (message: string) => Promise<void>
    clear: () => Promise<void>
    resume: () => Promise<{ state: WakaTimeImportState; apiKey: string | null }>
  }
  apps: {
    getIcon: (path: string | null) => Promise<string | null>
  }
  settings: {
    get: () => Promise<AppSettings>
    update: (patch: Partial<AppSettings>) => Promise<AppSettings>
  }
  achievements: {
    get: () => Promise<AchievementProgress>
    onUnlocked: (callback: (defs: AchievementDef[]) => void) => () => void
  }
  home: {
    getSummary: () => Promise<HomeSummary>
  }
  todo: {
    projects: {
      list: () => Promise<Project[]>
      create: (input: ProjectFormInput) => Promise<Project>
      update: (id: string, patch: ProjectFormInput) => Promise<Project>
      remove: (id: string) => Promise<void>
    }
    categories: {
      list: () => Promise<Category[]>
      create: (projectId: string, input: CategoryFormInput) => Promise<Category>
      update: (id: string, patch: CategoryFormInput) => Promise<Category>
      remove: (id: string) => Promise<void>
    }
    tasks: {
      list: () => Promise<Task[]>
      create: (categoryId: string, parentTaskId: string | null, input: TaskFormInput) => Promise<Task>
      update: (id: string, patch: TaskFormInput) => Promise<Task>
      remove: (id: string) => Promise<void>
      setStatus: (id: string, status: TaskStatus) => Promise<Task>
      start: (id: string) => Promise<Task>
      pause: (id: string) => Promise<Task>
      onRecurringDue: (callback: (task: { id: string; name: string }) => void) => () => void
    }
  }
  clock: {
    alarms: {
      list: () => Promise<Alarm[]>
      create: (input: AlarmFormInput) => Promise<Alarm>
      update: (id: string, patch: AlarmFormInput) => Promise<Alarm>
      remove: (id: string) => Promise<void>
    }
    timers: {
      list: () => Promise<CountdownTimer[]>
      create: (input: CountdownTimerFormInput) => Promise<CountdownTimer>
      remove: (id: string) => Promise<void>
      start: (id: string) => Promise<CountdownTimer>
      pause: (id: string) => Promise<CountdownTimer>
      restart: (id: string) => Promise<CountdownTimer>
    }
  }
  calendar: {
    calendars: {
      list: () => Promise<CalendarCollection[]>
      create: (name: string, color: string) => Promise<CalendarCollection>
      update: (
        id: string,
        patch: { name?: string; color?: string; visible?: boolean }
      ) => Promise<CalendarCollection>
      remove: (id: string) => Promise<void>
    }
    events: {
      list: () => Promise<CalendarEvent[]>
      create: (input: CalendarEventFormInput) => Promise<CalendarEvent>
      update: (id: string, patch: CalendarEventFormInput) => Promise<CalendarEvent>
      move: (id: string, startMs: number, endMs: number) => Promise<CalendarEvent>
      remove: (id: string) => Promise<void>
    }
    google: {
      getState: () => Promise<GoogleCalendarState>
      connect: () => Promise<GoogleCalendarState>
      disconnect: () => Promise<GoogleCalendarState>
      sync: (startMs?: number, endMs?: number) => Promise<GoogleCalendarState>
      setCredentials: (clientId: string, clientSecret: string) => Promise<GoogleCalendarState>
      clearCredentials: () => Promise<GoogleCalendarState>
    }
    onChanged: (callback: () => void) => () => void
    onReminder: (callback: (reminder: CalendarReminder) => void) => () => void
  }
  data: {
    export: () => Promise<{ canceled: boolean; path?: string }>
    import: () => Promise<{ canceled: boolean }>
    getBundle: () => Promise<DataBundle>
    restoreBundle: (bundle: Partial<DataBundle>) => Promise<void>
  }
  auth: {
    getState: () => Promise<AuthState>
    setIdentity: (mode: AuthMode, userId: string | null, skipLogin?: boolean) => Promise<AuthState>
    claimGuestData: (userId: string) => Promise<AuthState>
    onDeepLink: (callback: (url: string) => void) => () => void
  }
  system: {
    openExternal: (url: string) => Promise<void>
  }
  notes: {
    list: () => Promise<Note[]>
    create: (input: NoteFormInput) => Promise<Note>
    update: (id: string, patch: NoteFormInput) => Promise<Note>
    remove: (id: string) => Promise<void>
    move: (id: string, groupId: string | null, order: number) => Promise<Note[]>
    groups: {
      list: () => Promise<NoteGroup[]>
      create: (input: NoteGroupFormInput) => Promise<NoteGroup>
      update: (id: string, patch: NoteGroupFormInput) => Promise<NoteGroup>
      remove: (id: string) => Promise<void>
    }
    files: {
      list: () => Promise<NoteFile[]>
      create: (input: NoteFileFormInput) => Promise<NoteFile>
      update: (id: string, patch: { name: string }) => Promise<NoteFile>
      remove: (id: string) => Promise<void>
      move: (
        id: string,
        target: { groupId: string | null; parentNoteId: string | null },
        order: number
      ) => Promise<NoteFile[]>
      detach: (id: string) => Promise<void>
    }
  }
}

declare global {
  interface Window {
    electron: ElectronAPI
    api: Api
  }
}
