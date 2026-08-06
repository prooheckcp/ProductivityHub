import { BrowserWindow, ipcMain, shell } from 'electron'
import type {
  AlarmFormInput,
  AppDetailRange,
  AppSettings,
  CalendarEventFormInput,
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
import { getAppIconDataUrl } from './appIcons'
import { getAppDetail } from './appDetailStats'
import { getTimerDetail } from './timerDetailStats'
import { getLanguageDetail } from './codeDetailStats'
import { copyAttachment, deleteAttachmentIfExists, saveAttachment } from './attachments'
import { getCodeTrackerStatus, resetCodeTracking } from './codeTracker'
import { backupCurrentData, buildBundle, exportData, importData, restoreBundle } from './dataTransfer'
import { pickSyncedSettings } from '../shared/syncBundle'
import type { DataBundle } from '../shared/types'
import { getHomeSummary } from './homeSummary'
import { copyImage, deleteImageIfExists, saveImage } from './images'
import { applyLoginItemSetting } from './loginItem'
import { resizeOverlay, setOverlayEnabled, setOverlayIgnoreMouse, setOverlayInteracting } from './overlayWindow'
import { broadcast } from './broadcast'
import { listOverlayPins, removeOverlayPin, setOverlayPin } from './store/overlayPins'
import { getCodeStats, getStats, getTodoStats } from './stats'
import {
  getAchievementProgress,
  recordCellsCreated,
  recordNoteCreated,
  recordTaskCompleted,
  recordTaskUncompleted,
  recordTimerCreated,
  resetCodingProgress
} from './store/achievements'
import { resetCodingSessions } from './store/codeSessions'
import { getWakaTimeImportState } from './store/importedCoding'
import {
  clearImportedDays,
  firstTrackedDate,
  markImportFailed,
  markImportPending,
  resumableImport,
  saveImportedDays,
  storeKeyForPendingImport
} from './wakatimeImport'
import {
  createAlarm,
  createCountdownTimer,
  deleteAlarm,
  deleteCountdownTimer,
  listAlarms,
  listCountdownTimers,
  pauseCountdownTimer,
  restartCountdownTimer,
  startCountdownTimer,
  updateAlarm
} from './store/clock'
import {
  createEvent,
  createLocalCalendar,
  deleteEvent,
  deleteLocalCalendar,
  findCalendar,
  findEvent,
  listCalendars,
  listEvents,
  moveEvent,
  updateCalendar,
  updateEvent
} from './store/calendar'
import {
  clearGoogleCredentials,
  connectGoogle,
  deleteRemoteEvent,
  disconnectGoogle,
  getGoogleCalendarState,
  isGoogleConnected,
  pushEvent,
  setGoogleCredentials,
  syncGoogleCalendar
} from './googleCalendar'
import { defaultSyncWindow } from './calendarWindow'
import { getSettings, updateSettings } from './store/settings'
import { claimGuestData, getAuthState, setIdentity, type AuthMode } from './store/identity'
import {
  createCategory,
  createProject,
  createTask,
  deleteCategory,
  deleteProject,
  deleteTask,
  listCategories,
  listProjects,
  listTasks,
  pauseTask,
  setTaskStatus,
  startTask,
  updateCategory,
  updateProject,
  updateTask
} from './store/todo'
import {
  createTimer,
  deleteTimer,
  listTimers,
  pauseTimer,
  resetTimer,
  setManualTime,
  startTimer,
  updateTimer
} from './store/timers'
import {
  createNote,
  createNoteFile,
  createNoteGroup,
  deleteNote,
  deleteNoteFile,
  deleteNoteGroup,
  detachNoteFile,
  listNoteFiles,
  listNoteGroups,
  listNotes,
  moveNote,
  moveNoteFile,
  noteFilePaths,
  updateNote,
  updateNoteFile,
  updateNoteGroup
} from './store/notes'

export function registerIpcHandlers(): void {
  // ---- Overlay window ----
  // Fire-and-forget: the floating timer overlay toggles its own click-through
  // as the pointer moves on/off its buttons. `forward: true` keeps mouse-move
  // events flowing so hover still works while the window is click-through.
  // True while the pointer is over the overlay, so a resulting app activation
  // isn't treated as "reopen the main window" (buttons/body handle it themselves).
  ipcMain.on('overlay:set-interacting', (_event, interacting: boolean) => {
    setOverlayInteracting(interacting)
  })
  // Renderer toggles click-through as the pointer enters/leaves a card.
  ipcMain.on('overlay:set-ignore-mouse', (_event, ignore: boolean) => {
    setOverlayIgnoreMouse(ignore)
  })
  // The overlay renderer reports its content height so the window hugs the cards.
  ipcMain.on('overlay:resize', (_event, height: number) => {
    resizeOverlay(height)
  })

  // Clicking an overlay card's body opens that timer in the app.
  ipcMain.handle('overlay:open-timer', (_event, kind: 'timer' | 'countdown', id: string) => {
    const main = BrowserWindow.getAllWindows().find((w) => w.webContents.getURL().includes('index.html'))
    if (main) {
      main.show()
      main.focus()
    }
    broadcast('overlay:open-timer', kind, id)
  })

  // Timers pinned to the overlay / in-app corner. Any window can pin/unpin;
  // the change is broadcast so every window (main + overlay) refreshes.
  ipcMain.handle('overlay:pins:list', () => listOverlayPins())
  ipcMain.handle('overlay:pins:set', (_event, key: string, pinned: boolean) => {
    const next = setOverlayPin(key, pinned)
    broadcast('overlay:pins-changed')
    return next
  })

  // ---- Timers ----
  ipcMain.handle('timers:list', () => listTimers())

  ipcMain.handle('timers:create', (_event, input: TimerFormInput) => {
    const timer = createTimer(input)
    recordTimerCreated()
    return timer
  })

  ipcMain.handle('timers:update', (_event, id: string, patch: TimerFormInput) => {
    const existing = listTimers().find((t) => t.id === id)
    const updated = updateTimer(id, patch)
    if (existing?.imagePath && existing.imagePath !== patch.imagePath) {
      deleteImageIfExists(existing.imagePath)
    }
    return updated
  })

  ipcMain.handle('timers:delete', (_event, id: string) => {
    const timer = listTimers().find((t) => t.id === id)
    deleteTimer(id)
    removeOverlayPin(`t:${id}`)
    broadcast('overlay:pins-changed')
    if (timer) deleteImageIfExists(timer.imagePath)
  })

  ipcMain.handle('timers:start', (_event, id: string) => {
    const timer = startTimer(id)
    // Starting a timer auto-pins it to the overlay / in-app corner.
    setOverlayPin(`t:${id}`, true)
    broadcast('overlay:pins-changed')
    return timer
  })
  ipcMain.handle('timers:pause', (_event, id: string) => pauseTimer(id))
  ipcMain.handle('timers:reset', (_event, id: string) => resetTimer(id))
  ipcMain.handle('timers:setManualTime', (_event, id: string, ms: number) => setManualTime(id, ms))

  // ---- Images ----
  ipcMain.handle('images:save', (_event, fileName: string, data: Uint8Array) => saveImage(fileName, data))
  ipcMain.handle('images:delete', (_event, path: string) => deleteImageIfExists(path))

  // ---- Attachments (e.g. PDFs) ----
  ipcMain.handle('attachments:save', (_event, fileName: string, data: Uint8Array) => saveAttachment(fileName, data))
  ipcMain.handle('attachments:delete', (_event, path: string) => deleteAttachmentIfExists(path))
  ipcMain.handle('attachments:open', (_event, path: string) => shell.openPath(path))
  ipcMain.handle('attachments:copy', (_event, path: string) => copyAttachment(path))
  ipcMain.handle('images:copy', (_event, path: string) => copyImage(path))

  // ---- Stats ----
  ipcMain.handle('stats:get', (_event, query: StatsQuery) => getStats(query))
  ipcMain.handle('stats:getTodo', (_event, query: StatsQuery) => getTodoStats(query))
  ipcMain.handle('stats:getCode', (_event, query: StatsQuery) => getCodeStats(query))
  ipcMain.handle('stats:getAppDetail', (_event, appName: string, range: AppDetailRange = 'all') =>
    getAppDetail(appName, range)
  )
  ipcMain.handle('stats:getTimerDetail', (_event, timerId: string, range: AppDetailRange = 'all') =>
    getTimerDetail(timerId, range)
  )
  ipcMain.handle('stats:getLanguageDetail', (_event, language: string, range: AppDetailRange = 'all') =>
    getLanguageDetail(language, range)
  )
  ipcMain.handle('code:getStatus', () => getCodeTrackerStatus())
  ipcMain.handle('code:resetStats', () => {
    resetCodingSessions()
    resetCodingProgress()
    resetCodeTracking()
  })
  ipcMain.handle('apps:getIcon', (_event, path: string | null) => getAppIconDataUrl(path))

  // ---- WakaTime history import ----
  // The renderer drives this (it holds the Supabase session needed to call the
  // edge function); main owns persistence and the encrypted key.
  ipcMain.handle('wakatime:getState', () => getWakaTimeImportState())
  ipcMain.handle('wakatime:firstTrackedDate', () => firstTrackedDate())
  ipcMain.handle('wakatime:beginImport', (_event, apiKey: string) => {
    storeKeyForPendingImport(apiKey)
    markImportPending(null, 0)
  })
  ipcMain.handle('wakatime:updateProgress', (_event, dumpId: string | null, percent: number) =>
    markImportPending(dumpId, percent)
  )
  ipcMain.handle('wakatime:saveImport', (_event, days: ImportedCodingDay[], summary: WakaTimeImportSummary) =>
    saveImportedDays(days, summary)
  )
  ipcMain.handle('wakatime:fail', (_event, message: string) => markImportFailed(message))
  ipcMain.handle('wakatime:clear', () => clearImportedDays())
  ipcMain.handle('wakatime:resume', () => resumableImport())

  // ---- Settings ----
  ipcMain.handle('settings:get', () => getSettings())
  ipcMain.handle('settings:update', (_event, patch: Partial<AppSettings>) => {
    const updated = updateSettings(patch)
    if (patch.launchAtLogin !== undefined) applyLoginItemSetting(updated.launchAtLogin)
    if (patch.showTimerOverlay !== undefined) setOverlayEnabled(updated.showTimerOverlay)
    return updated
  })

  // ---- Achievements ----
  ipcMain.handle('achievements:get', () => getAchievementProgress())

  // ---- Home ----
  ipcMain.handle('home:getSummary', () => getHomeSummary())

  // ---- To-Do: projects ----
  ipcMain.handle('todo:projects:list', () => listProjects())
  ipcMain.handle('todo:projects:create', (_event, input: ProjectFormInput) => createProject(input))
  ipcMain.handle('todo:projects:update', (_event, id: string, patch: ProjectFormInput) => updateProject(id, patch))
  ipcMain.handle('todo:projects:delete', (_event, id: string) => deleteProject(id))

  // ---- To-Do: categories ----
  ipcMain.handle('todo:categories:list', () => listCategories())
  ipcMain.handle('todo:categories:create', (_event, projectId: string, input: CategoryFormInput) =>
    createCategory(projectId, input)
  )
  ipcMain.handle('todo:categories:update', (_event, id: string, patch: CategoryFormInput) =>
    updateCategory(id, patch)
  )
  ipcMain.handle('todo:categories:delete', (_event, id: string) => deleteCategory(id))

  // ---- To-Do: tasks ----
  ipcMain.handle('todo:tasks:list', () => listTasks())
  ipcMain.handle(
    'todo:tasks:create',
    (_event, categoryId: string, parentTaskId: string | null, input: TaskFormInput) =>
      createTask(categoryId, parentTaskId, input)
  )
  ipcMain.handle('todo:tasks:update', (_event, id: string, patch: TaskFormInput) => {
    const existing = listTasks().find((t) => t.id === id)
    const updated = updateTask(id, patch)
    const removedImages = (existing?.images ?? []).filter((path) => !patch.images.includes(path))
    removedImages.forEach(deleteImageIfExists)
    return updated
  })
  ipcMain.handle('todo:tasks:delete', (_event, id: string) => {
    const task = listTasks().find((t) => t.id === id)
    deleteTask(id)
    task?.images.forEach(deleteImageIfExists)
  })
  ipcMain.handle('todo:tasks:setStatus', (_event, id: string, status: TaskStatus) => {
    const { task, changed } = setTaskStatus(id, status)
    if (changed) {
      if (status === 'finished') recordTaskCompleted()
      else recordTaskUncompleted()
    }
    return task
  })
  ipcMain.handle('todo:tasks:start', (_event, id: string) => startTask(id))
  ipcMain.handle('todo:tasks:pause', (_event, id: string) => pauseTask(id))

  // ---- Clock: alarms ----
  ipcMain.handle('clock:alarms:list', () => listAlarms())
  ipcMain.handle('clock:alarms:create', (_event, input: AlarmFormInput) => createAlarm(input))
  ipcMain.handle('clock:alarms:update', (_event, id: string, patch: AlarmFormInput) => updateAlarm(id, patch))
  ipcMain.handle('clock:alarms:delete', (_event, id: string) => deleteAlarm(id))

  // ---- Clock: countdown timers ----
  ipcMain.handle('clock:timers:list', () => listCountdownTimers())
  ipcMain.handle('clock:timers:create', (_event, input: CountdownTimerFormInput) => createCountdownTimer(input))
  ipcMain.handle('clock:timers:delete', (_event, id: string) => {
    deleteCountdownTimer(id)
    removeOverlayPin(`c:${id}`)
    broadcast('overlay:pins-changed')
  })
  ipcMain.handle('clock:timers:start', (_event, id: string) => {
    const timer = startCountdownTimer(id)
    setOverlayPin(`c:${id}`, true)
    broadcast('overlay:pins-changed')
    return timer
  })
  ipcMain.handle('clock:timers:pause', (_event, id: string) => pauseCountdownTimer(id))
  ipcMain.handle('clock:timers:restart', (_event, id: string) => restartCountdownTimer(id))

  // ---- Calendar ----
  // Local calendars work with no account at all. When an event belongs to a
  // Google calendar the write is mirrored upstream immediately; if that fails
  // (offline, transient error) the event keeps its `pendingSync` flag and the
  // next sync flushes it, so nothing is lost by being offline.
  async function pushIfGoogle(eventId: string): Promise<void> {
    const event = findEvent(eventId)
    if (!event?.pendingSync || !isGoogleConnected()) return
    const calendar = findCalendar(event.calendarId)
    if (!calendar?.googleId || calendar.readOnly) return
    try {
      await pushEvent(event, calendar.googleId)
    } catch (error) {
      console.error(`Failed to push calendar event ${eventId} to Google:`, error)
    }
  }

  ipcMain.handle('calendar:calendars:list', () => listCalendars())
  ipcMain.handle('calendar:calendars:create', (_event, name: string, color: string) =>
    createLocalCalendar(name, color)
  )
  ipcMain.handle(
    'calendar:calendars:update',
    (_event, id: string, patch: { name?: string; color?: string; visible?: boolean }) =>
      updateCalendar(id, patch)
  )
  ipcMain.handle('calendar:calendars:delete', (_event, id: string) => deleteLocalCalendar(id))

  ipcMain.handle('calendar:events:list', () => listEvents())

  ipcMain.handle('calendar:events:create', async (_event, input: CalendarEventFormInput) => {
    const created = createEvent(input)
    await pushIfGoogle(created.id)
    // Re-read so the renderer gets the googleEventId and cleared pendingSync
    // that a successful push just wrote.
    return findEvent(created.id) ?? created
  })

  ipcMain.handle('calendar:events:update', async (_event, id: string, patch: CalendarEventFormInput) => {
    const updated = updateEvent(id, patch)
    await pushIfGoogle(id)
    return findEvent(id) ?? updated
  })

  ipcMain.handle('calendar:events:move', async (_event, id: string, startMs: number, endMs: number) => {
    const moved = moveEvent(id, startMs, endMs)
    await pushIfGoogle(id)
    return findEvent(id) ?? moved
  })

  ipcMain.handle('calendar:events:delete', async (_event, id: string) => {
    const event = findEvent(id)
    if (event?.googleEventId && isGoogleConnected()) {
      const calendar = findCalendar(event.calendarId)
      if (calendar?.googleId && !calendar.readOnly) {
        try {
          await deleteRemoteEvent(calendar.googleId, event.googleEventId)
        } catch (error) {
          // Deleting locally anyway: the next sync re-pulls it, which surfaces
          // the failure as "it came back" rather than hiding a live event.
          console.error(`Failed to delete Google event ${event.googleEventId}:`, error)
        }
      }
    }
    deleteEvent(id)
  })

  // ---- Calendar: Google connection ----
  ipcMain.handle('calendar:google:getState', () => getGoogleCalendarState())
  ipcMain.handle('calendar:google:connect', async () => {
    const state = await connectGoogle()
    // A fresh connection with no events on screen looks broken, so pull straight
    // away rather than waiting for the 5-minute background tick.
    if (state.status === 'connected') {
      const { startMs, endMs } = defaultSyncWindow()
      return syncGoogleCalendar(startMs, endMs)
    }
    return state
  })
  ipcMain.handle('calendar:google:disconnect', () => disconnectGoogle())
  ipcMain.handle('calendar:google:sync', (_event, startMs?: number, endMs?: number) => {
    const fallback = defaultSyncWindow()
    return syncGoogleCalendar(startMs ?? fallback.startMs, endMs ?? fallback.endMs)
  })
  ipcMain.handle('calendar:google:setCredentials', (_event, clientId: string, clientSecret: string) => {
    setGoogleCredentials(clientId, clientSecret)
    return getGoogleCalendarState()
  })
  ipcMain.handle('calendar:google:clearCredentials', () => {
    clearGoogleCredentials()
    return getGoogleCalendarState()
  })

  // ---- Notes ----
  ipcMain.handle('notes:list', () => listNotes())
  ipcMain.handle('notes:create', (_event, input: NoteFormInput) => {
    const note = createNote(input)
    recordNoteCreated()
    recordCellsCreated(note.blocks.length)
    return note
  })
  ipcMain.handle('notes:update', (_event, id: string, patch: NoteFormInput) => {
    const existing = listNotes().find((n) => n.id === id)
    const updated = updateNote(id, patch)
    // Count any net-new cells (blocks) toward the note-cell achievements.
    recordCellsCreated(updated.blocks.length - (existing?.blocks.length ?? 0))
    // Delete files whose blocks were removed. Route each removed path to the
    // right deleter based on the block type it came from.
    const nextPaths = new Set(noteFilePaths(updated))
    for (const block of existing?.blocks ?? []) {
      if (block.type === 'image' && !nextPaths.has(block.path)) deleteImageIfExists(block.path)
      if (block.type === 'pdf' && !nextPaths.has(block.path)) deleteAttachmentIfExists(block.path)
    }
    return updated
  })
  ipcMain.handle('notes:delete', (_event, id: string) => {
    const note = listNotes().find((n) => n.id === id)
    // deleteNote also removes files nested under the note, returning their paths.
    const childFilePaths = deleteNote(id)
    for (const block of note?.blocks ?? []) {
      if (block.type === 'image') deleteImageIfExists(block.path)
      if (block.type === 'pdf') deleteAttachmentIfExists(block.path)
    }
    // Child files may be images or PDFs/other. Both deleters are existence-checked
    // and target different dirs, so trying both per path is safe.
    for (const path of childFilePaths) {
      deleteImageIfExists(path)
      deleteAttachmentIfExists(path)
    }
  })
  ipcMain.handle('notes:move', (_event, id: string, groupId: string | null, order: number) =>
    moveNote(id, groupId, order)
  )

  // ---- Note groups ----
  ipcMain.handle('notes:groups:list', () => listNoteGroups())
  ipcMain.handle('notes:groups:create', (_event, input: NoteGroupFormInput) => createNoteGroup(input))
  ipcMain.handle('notes:groups:update', (_event, id: string, patch: NoteGroupFormInput) =>
    updateNoteGroup(id, patch)
  )
  ipcMain.handle('notes:groups:delete', (_event, id: string) => deleteNoteGroup(id))

  // ---- Note files (tree attachments) ----
  ipcMain.handle('notes:files:list', () => listNoteFiles())
  ipcMain.handle('notes:files:create', (_event, input: NoteFileFormInput) => createNoteFile(input))
  ipcMain.handle('notes:files:update', (_event, id: string, patch: { name: string }) => updateNoteFile(id, patch))
  ipcMain.handle('notes:files:delete', (_event, id: string) => {
    const removed = deleteNoteFile(id)
    if (removed) {
      if (removed.kind === 'image') deleteImageIfExists(removed.path)
      else deleteAttachmentIfExists(removed.path)
    }
  })
  ipcMain.handle(
    'notes:files:move',
    (_event, id: string, target: { groupId: string | null; parentNoteId: string | null }, order: number) =>
      moveNoteFile(id, target, order)
  )
  ipcMain.handle('notes:files:detach', (_event, id: string) => detachNoteFile(id))

  // ---- Data export/import ----
  ipcMain.handle('data:export', () => exportData())
  ipcMain.handle('data:import', () => importData())

  // ---- Auth / identity ----
  // The renderer owns the Supabase session; the main process only tracks which
  // identity is active so the store layer reads/writes the right data dir.
  ipcMain.handle('auth:getState', () => getAuthState())
  ipcMain.handle('auth:setIdentity', (_event, mode: AuthMode, userId: string | null, skipLogin?: boolean) =>
    setIdentity(mode, userId, skipLogin)
  )
  ipcMain.handle('auth:claimGuestData', (_event, userId: string) => claimGuestData(userId))

  // Open an external URL in the user's browser (used to start OAuth sign-in).
  ipcMain.handle('system:openExternal', (_event, url: string) => shell.openExternal(url))

  // ---- Cloud sync payload ----
  // Read the current identity's full snapshot (for pushing to the cloud) and
  // restore a snapshot pulled from the cloud back into local stores.
  ipcMain.handle('data:getBundle', () => buildBundle())
  ipcMain.handle('data:restoreBundle', (_event, bundle: Partial<DataBundle>) => {
    // Always snapshot the current data first — a restore overwrites the live
    // files, and this guarantees a recovery point.
    backupCurrentData('pre-restore')
    // Keep machine-only settings (launchAtLogin, showTimerOverlay) local, but
    // apply the synced theme fields on top.
    restoreBundle(bundle, { skipSettings: true })
    if (bundle.settings) updateSettings(pickSyncedSettings(bundle.settings))
  })
}
