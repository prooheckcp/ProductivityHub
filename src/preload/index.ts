import { contextBridge, ipcRenderer } from 'electron'
import type { IpcRendererEvent } from 'electron'
import { electronAPI } from '@electron-toolkit/preload'
import type {
  AchievementDef,
  AlarmFormInput,
  AppDetailRange,
  AppSettings,
  CalendarEventFormInput,
  CalendarReminder,
  CategoryFormInput,
  CountdownTimerFormInput,
  ImportedCodingDay,
  NoteFileFormInput,
  NoteFormInput,
  NoteGroupFormInput,
  ProjectFormInput,
  StatsQuery,
  TaskFormInput,
  TaskStatus,
  TimerFormInput,
  WakaTimeImportSummary
} from '../shared/types'

const api = {
  overlay: {
    // Report pointer-over-overlay so the app doesn't treat the resulting
    // activation as "reopen the main window" (buttons act in place).
    setInteracting: (interacting: boolean) => ipcRenderer.send('overlay:set-interacting', interacting),
    // Toggle overlay click-through (true = clicks pass through to the desktop).
    setIgnoreMouse: (ignore: boolean) => ipcRenderer.send('overlay:set-ignore-mouse', ignore),
    // Report the overlay's content height so the window hugs the cards.
    resize: (height: number) => ipcRenderer.send('overlay:resize', height),
    pins: {
      list: () => ipcRenderer.invoke('overlay:pins:list'),
      set: (key: string, pinned: boolean) => ipcRenderer.invoke('overlay:pins:set', key, pinned)
    },
    onPinsChanged: (callback: () => void) => {
      const handler = (): void => callback()
      ipcRenderer.on('overlay:pins-changed', handler)
      return () => ipcRenderer.removeListener('overlay:pins-changed', handler)
    },
    // Open a pinned timer in the main app (from an overlay card-body click).
    openTimer: (kind: 'timer' | 'countdown', id: string) =>
      ipcRenderer.invoke('overlay:open-timer', kind, id),
    onOpenTimer: (callback: (kind: 'timer' | 'countdown', id: string) => void) => {
      const handler = (_e: IpcRendererEvent, kind: 'timer' | 'countdown', id: string): void => callback(kind, id)
      ipcRenderer.on('overlay:open-timer', handler)
      return () => ipcRenderer.removeListener('overlay:open-timer', handler)
    }
  },
  timers: {
    list: () => ipcRenderer.invoke('timers:list'),
    create: (input: TimerFormInput) => ipcRenderer.invoke('timers:create', input),
    update: (id: string, patch: TimerFormInput) => ipcRenderer.invoke('timers:update', id, patch),
    remove: (id: string) => ipcRenderer.invoke('timers:delete', id),
    start: (id: string) => ipcRenderer.invoke('timers:start', id),
    pause: (id: string) => ipcRenderer.invoke('timers:pause', id),
    reset: (id: string) => ipcRenderer.invoke('timers:reset', id),
    setManualTime: (id: string, ms: number) => ipcRenderer.invoke('timers:setManualTime', id, ms)
  },
  images: {
    save: (fileName: string, data: Uint8Array) => ipcRenderer.invoke('images:save', fileName, data),
    delete: (path: string) => ipcRenderer.invoke('images:delete', path),
    copy: (path: string) => ipcRenderer.invoke('images:copy', path)
  },
  attachments: {
    save: (fileName: string, data: Uint8Array) => ipcRenderer.invoke('attachments:save', fileName, data),
    delete: (path: string) => ipcRenderer.invoke('attachments:delete', path),
    open: (path: string) => ipcRenderer.invoke('attachments:open', path),
    copy: (path: string) => ipcRenderer.invoke('attachments:copy', path)
  },
  stats: {
    get: (query: StatsQuery) => ipcRenderer.invoke('stats:get', query),
    getTodo: (query: StatsQuery) => ipcRenderer.invoke('stats:getTodo', query),
    getCode: (query: StatsQuery) => ipcRenderer.invoke('stats:getCode', query),
    getAppDetail: (appName: string, range: AppDetailRange) =>
      ipcRenderer.invoke('stats:getAppDetail', appName, range),
    getTimerDetail: (timerId: string, range: AppDetailRange) =>
      ipcRenderer.invoke('stats:getTimerDetail', timerId, range),
    getLanguageDetail: (language: string, range: AppDetailRange) =>
      ipcRenderer.invoke('stats:getLanguageDetail', language, range)
  },
  code: {
    getStatus: () => ipcRenderer.invoke('code:getStatus'),
    resetStats: () => ipcRenderer.invoke('code:resetStats')
  },
  wakatime: {
    getState: () => ipcRenderer.invoke('wakatime:getState'),
    firstTrackedDate: () => ipcRenderer.invoke('wakatime:firstTrackedDate'),
    beginImport: (apiKey: string) => ipcRenderer.invoke('wakatime:beginImport', apiKey),
    updateProgress: (dumpId: string | null, percent: number) =>
      ipcRenderer.invoke('wakatime:updateProgress', dumpId, percent),
    saveImport: (days: ImportedCodingDay[], summary: WakaTimeImportSummary) =>
      ipcRenderer.invoke('wakatime:saveImport', days, summary),
    fail: (message: string) => ipcRenderer.invoke('wakatime:fail', message),
    clear: () => ipcRenderer.invoke('wakatime:clear'),
    /** Returns the pending import (if any) plus its key, so a relaunch can pick
     * up polling a dump that was still building when the app closed. */
    resume: () => ipcRenderer.invoke('wakatime:resume')
  },
  apps: {
    getIcon: (path: string | null) => ipcRenderer.invoke('apps:getIcon', path)
  },
  settings: {
    get: () => ipcRenderer.invoke('settings:get'),
    update: (patch: Partial<AppSettings>) => ipcRenderer.invoke('settings:update', patch)
  },
  achievements: {
    get: () => ipcRenderer.invoke('achievements:get'),
    onUnlocked: (callback: (defs: AchievementDef[]) => void) => {
      const listener = (_event: IpcRendererEvent, defs: AchievementDef[]): void => callback(defs)
      ipcRenderer.on('achievements:unlocked', listener)
      return () => ipcRenderer.removeListener('achievements:unlocked', listener)
    }
  },
  home: {
    getSummary: () => ipcRenderer.invoke('home:getSummary')
  },
  todo: {
    projects: {
      list: () => ipcRenderer.invoke('todo:projects:list'),
      create: (input: ProjectFormInput) => ipcRenderer.invoke('todo:projects:create', input),
      update: (id: string, patch: ProjectFormInput) => ipcRenderer.invoke('todo:projects:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('todo:projects:delete', id)
    },
    categories: {
      list: () => ipcRenderer.invoke('todo:categories:list'),
      create: (projectId: string, input: CategoryFormInput) =>
        ipcRenderer.invoke('todo:categories:create', projectId, input),
      update: (id: string, patch: CategoryFormInput) => ipcRenderer.invoke('todo:categories:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('todo:categories:delete', id)
    },
    tasks: {
      list: () => ipcRenderer.invoke('todo:tasks:list'),
      create: (categoryId: string, parentTaskId: string | null, input: TaskFormInput) =>
        ipcRenderer.invoke('todo:tasks:create', categoryId, parentTaskId, input),
      update: (id: string, patch: TaskFormInput) => ipcRenderer.invoke('todo:tasks:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('todo:tasks:delete', id),
      setStatus: (id: string, status: TaskStatus) => ipcRenderer.invoke('todo:tasks:setStatus', id, status),
      start: (id: string) => ipcRenderer.invoke('todo:tasks:start', id),
      pause: (id: string) => ipcRenderer.invoke('todo:tasks:pause', id),
      onRecurringDue: (callback: (task: { id: string; name: string }) => void) => {
        const listener = (_event: IpcRendererEvent, task: { id: string; name: string }): void => callback(task)
        ipcRenderer.on('todo:recurring-due', listener)
        return () => ipcRenderer.removeListener('todo:recurring-due', listener)
      }
    }
  },
  clock: {
    alarms: {
      list: () => ipcRenderer.invoke('clock:alarms:list'),
      create: (input: AlarmFormInput) => ipcRenderer.invoke('clock:alarms:create', input),
      update: (id: string, patch: AlarmFormInput) => ipcRenderer.invoke('clock:alarms:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('clock:alarms:delete', id)
    },
    timers: {
      list: () => ipcRenderer.invoke('clock:timers:list'),
      create: (input: CountdownTimerFormInput) => ipcRenderer.invoke('clock:timers:create', input),
      remove: (id: string) => ipcRenderer.invoke('clock:timers:delete', id),
      start: (id: string) => ipcRenderer.invoke('clock:timers:start', id),
      pause: (id: string) => ipcRenderer.invoke('clock:timers:pause', id),
      restart: (id: string) => ipcRenderer.invoke('clock:timers:restart', id)
    }
  },
  calendar: {
    calendars: {
      list: () => ipcRenderer.invoke('calendar:calendars:list'),
      create: (name: string, color: string) => ipcRenderer.invoke('calendar:calendars:create', name, color),
      update: (id: string, patch: { name?: string; color?: string; visible?: boolean }) =>
        ipcRenderer.invoke('calendar:calendars:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('calendar:calendars:delete', id)
    },
    events: {
      list: () => ipcRenderer.invoke('calendar:events:list'),
      create: (input: CalendarEventFormInput) => ipcRenderer.invoke('calendar:events:create', input),
      update: (id: string, patch: CalendarEventFormInput) => ipcRenderer.invoke('calendar:events:update', id, patch),
      move: (id: string, startMs: number, endMs: number) =>
        ipcRenderer.invoke('calendar:events:move', id, startMs, endMs),
      remove: (id: string) => ipcRenderer.invoke('calendar:events:delete', id)
    },
    google: {
      getState: () => ipcRenderer.invoke('calendar:google:getState'),
      connect: () => ipcRenderer.invoke('calendar:google:connect'),
      disconnect: () => ipcRenderer.invoke('calendar:google:disconnect'),
      sync: (startMs?: number, endMs?: number) => ipcRenderer.invoke('calendar:google:sync', startMs, endMs),
      setCredentials: (clientId: string, clientSecret: string) =>
        ipcRenderer.invoke('calendar:google:setCredentials', clientId, clientSecret),
      clearCredentials: () => ipcRenderer.invoke('calendar:google:clearCredentials')
    },
    // Fired after a background sync pulled changes nobody in the renderer asked
    // for, so the open grid can re-read instead of showing stale events.
    onChanged: (callback: () => void) => {
      const handler = (): void => callback()
      ipcRenderer.on('calendar:changed', handler)
      return () => ipcRenderer.removeListener('calendar:changed', handler)
    },
    // An event reminder came due — drives the in-app toast, alongside the OS
    // notification the main process already raised.
    onReminder: (callback: (reminder: CalendarReminder) => void) => {
      const handler = (_e: IpcRendererEvent, reminder: CalendarReminder): void => callback(reminder)
      ipcRenderer.on('calendar:reminder', handler)
      return () => ipcRenderer.removeListener('calendar:reminder', handler)
    }
  },
  data: {
    export: () => ipcRenderer.invoke('data:export'),
    import: () => ipcRenderer.invoke('data:import'),
    getBundle: () => ipcRenderer.invoke('data:getBundle'),
    restoreBundle: (bundle: unknown) => ipcRenderer.invoke('data:restoreBundle', bundle)
  },
  auth: {
    getState: () => ipcRenderer.invoke('auth:getState'),
    setIdentity: (mode: 'guest' | 'account', userId: string | null, skipLogin?: boolean) =>
      ipcRenderer.invoke('auth:setIdentity', mode, userId, skipLogin),
    claimGuestData: (userId: string) => ipcRenderer.invoke('auth:claimGuestData', userId),
    onDeepLink: (callback: (url: string) => void) => {
      const handler = (_e: IpcRendererEvent, url: string): void => callback(url)
      ipcRenderer.on('auth:deep-link', handler)
      return () => ipcRenderer.removeListener('auth:deep-link', handler)
    }
  },
  system: {
    openExternal: (url: string) => ipcRenderer.invoke('system:openExternal', url)
  },
  notes: {
    list: () => ipcRenderer.invoke('notes:list'),
    create: (input: NoteFormInput) => ipcRenderer.invoke('notes:create', input),
    update: (id: string, patch: NoteFormInput) => ipcRenderer.invoke('notes:update', id, patch),
    remove: (id: string) => ipcRenderer.invoke('notes:delete', id),
    move: (id: string, groupId: string | null, order: number) =>
      ipcRenderer.invoke('notes:move', id, groupId, order),
    groups: {
      list: () => ipcRenderer.invoke('notes:groups:list'),
      create: (input: NoteGroupFormInput) => ipcRenderer.invoke('notes:groups:create', input),
      update: (id: string, patch: NoteGroupFormInput) => ipcRenderer.invoke('notes:groups:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('notes:groups:delete', id)
    },
    files: {
      list: () => ipcRenderer.invoke('notes:files:list'),
      create: (input: NoteFileFormInput) => ipcRenderer.invoke('notes:files:create', input),
      update: (id: string, patch: { name: string }) => ipcRenderer.invoke('notes:files:update', id, patch),
      remove: (id: string) => ipcRenderer.invoke('notes:files:delete', id),
      move: (id: string, target: { groupId: string | null; parentNoteId: string | null }, order: number) =>
        ipcRenderer.invoke('notes:files:move', id, target, order),
      detach: (id: string) => ipcRenderer.invoke('notes:files:detach', id)
    }
  }
}

if (process.contextIsolated) {
  try {
    contextBridge.exposeInMainWorld('electron', electronAPI)
    contextBridge.exposeInMainWorld('api', api)
  } catch (error) {
    console.error(error)
  }
} else {
  // @ts-ignore (define in dts)
  window.electron = electronAPI
  // @ts-ignore (define in dts)
  window.api = api
}
