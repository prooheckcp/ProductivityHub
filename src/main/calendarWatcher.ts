import { Notification } from 'electron'
import { broadcast } from './broadcast'
import { nextOccurrenceAfter } from '../shared/calendarRecurrence'
import { listCalendars, listEvents, markReminderFired, reminderKey } from './store/calendar'
import { isGoogleConnected, syncGoogleCalendar } from './googleCalendar'
import { defaultSyncWindow } from './calendarWindow'

// Reminders only ever land on a whole minute, so a 20s tick is comfortably
// precise while staying far cheaper than the 1s clock watcher next door.
const CHECK_INTERVAL_MS = 20_000

// How often to pull Google in the background. Google's own clients poll on a
// similar order; more often mostly buys quota consumption.
const SYNC_INTERVAL_MS = 5 * 60 * 1000

// A reminder whose moment passed more than this long ago is dropped rather than
// fired. Without it, launching the app after a week away would dump a pile of
// notifications for meetings that already happened.
const MISSED_REMINDER_GRACE_MS = 5 * 60 * 1000

let checkHandle: NodeJS.Timeout | null = null
let syncHandle: NodeJS.Timeout | null = null

function formatEventTime(startMs: number, allDay: boolean): string {
  if (allDay) return 'All day'
  return new Date(startMs).toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' })
}

function describeLead(minutes: number): string {
  if (minutes <= 0) return 'Starting now'
  if (minutes < 60) return `In ${minutes} min`
  if (minutes % 60 === 0) return `In ${minutes / 60}h`
  return `In ${Math.floor(minutes / 60)}h ${minutes % 60}m`
}

function checkReminders(): void {
  const now = Date.now()
  const calendars = new Map(listCalendars().map((calendar) => [calendar.id, calendar]))

  for (const event of listEvents()) {
    if (event.reminderMinutes.length === 0) continue
    // A hidden calendar shouldn't be sending notifications — unchecking it in the
    // sidebar is the natural way to mute a noisy shared calendar.
    if (calendars.get(event.calendarId)?.visible === false) continue

    for (const minutes of event.reminderMinutes) {
      const leadMs = minutes * 60_000
      // The occurrence this reminder could be for: the first one whose trigger
      // point hasn't yet fallen outside the grace window.
      const occurrence = nextOccurrenceAfter(event, now - MISSED_REMINDER_GRACE_MS + leadMs)
      if (!occurrence) continue

      const triggerAt = occurrence.startMs - leadMs
      if (triggerAt > now) continue
      if (now - triggerAt > MISSED_REMINDER_GRACE_MS) continue
      if (event.firedReminders.includes(reminderKey(occurrence.startMs, minutes))) continue

      markReminderFired(event.id, occurrence.startMs, minutes)
      const when = formatEventTime(occurrence.startMs, event.allDay)
      const detail = event.location
        ? `${describeLead(minutes)} · ${when} · ${event.location}`
        : `${describeLead(minutes)} · ${when}`

      // Two channels on purpose. The OS notification reaches the user when the
      // window is closed or in the background — which, for an app that hides to
      // the tray, is most of the time. The in-app toast covers the case the OS
      // one can't: the user is looking right at the app, where a system banner
      // is easy to miss (or suppressed outright by Do Not Disturb / Focus).
      if (Notification.isSupported()) {
        new Notification({ title: `📅 ${event.title}`, body: detail }).show()
      }
      broadcast('calendar:reminder', {
        eventId: event.id,
        title: event.title,
        detail,
        startMs: occurrence.startMs,
        minutesBefore: minutes
      })
    }
  }
}

function backgroundSync(): void {
  if (!isGoogleConnected()) return
  const { startMs, endMs } = defaultSyncWindow()
  // Errors are recorded on the sync state for the UI to surface; a failed
  // background pull must never take the process down.
  void syncGoogleCalendar(startMs, endMs)
    // Tell any open window to re-read: this sync was nobody's explicit request,
    // so without a nudge the grid would keep showing pre-sync data.
    .then(() => broadcast('calendar:changed'))
    .catch((error) => {
      console.error('Background Google Calendar sync failed:', error)
    })
}

export function startCalendarWatcher(): void {
  if (checkHandle) return
  checkHandle = setInterval(checkReminders, CHECK_INTERVAL_MS)
  syncHandle = setInterval(backgroundSync, SYNC_INTERVAL_MS)
  checkReminders()
  backgroundSync()
}

export function stopCalendarWatcher(): void {
  if (checkHandle) {
    clearInterval(checkHandle)
    checkHandle = null
  }
  if (syncHandle) {
    clearInterval(syncHandle)
    syncHandle = null
  }
}
