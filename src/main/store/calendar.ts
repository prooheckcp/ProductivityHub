import { randomUUID } from 'crypto'
import type {
  CalendarCollection,
  CalendarEvent,
  CalendarEventFormInput,
  GoogleCalendarState
} from '../../shared/types'
import { dataFile } from './paths'
import { readJsonFile, writeJsonFile } from './jsonFile'

const DAY_MS = 24 * 60 * 60 * 1000

/** Local midnight — day arithmetic has to ignore the time of day. */
function startOfDay(ms: number): number {
  const date = new Date(ms)
  return new Date(date.getFullYear(), date.getMonth(), date.getDate()).getTime()
}

const calendarsFile = (): string => dataFile('calendars.json')
const eventsFile = (): string => dataFile('calendar-events.json')
const googleStateFile = (): string => dataFile('google-calendar.json')

/** The calendar every install has, whether or not an account is ever connected.
 *  Nothing about the calendar tab requires Google — this is what makes that true. */
export const LOCAL_CALENDAR_ID = 'local-default'

/** Google calendar ids are stable, account-scoped strings, so deriving our
 *  collection id from them removes the need for a separate mapping table. */
export function googleCollectionId(googleId: string): string {
  return `google:${googleId}`
}

// ---- Loading / saving ----

function defaultLocalCalendar(): CalendarCollection {
  const now = Date.now()
  return {
    id: LOCAL_CALENDAR_ID,
    googleId: null,
    name: 'My Calendar',
    color: 'indigo',
    visible: true,
    readOnly: false,
    primary: false,
    source: 'local',
    order: 0,
    createdAt: now,
    updatedAt: now
  }
}

function loadCalendars(): CalendarCollection[] {
  const stored = readJsonFile<CalendarCollection[]>(calendarsFile(), [])
  // Bootstrapping on read (rather than at install time) means a user who deletes
  // calendars.json, or an account whose data dir is brand new, still lands on a
  // working calendar instead of an empty page with no way to add an event.
  if (!stored.some((calendar) => calendar.id === LOCAL_CALENDAR_ID)) {
    return [defaultLocalCalendar(), ...stored]
  }
  return stored
}

function saveCalendars(calendars: CalendarCollection[]): void {
  writeJsonFile(calendarsFile(), calendars)
}

function normalizeEvent(event: CalendarEvent): CalendarEvent {
  return {
    ...event,
    description: event.description ?? '',
    location: event.location ?? '',
    recurrence: event.recurrence ?? null,
    recurringEventId: event.recurringEventId ?? null,
    reminderMinutes: event.reminderMinutes ?? [],
    taskIds: event.taskIds ?? [],
    firedReminders: event.firedReminders ?? [],
    color: event.color ?? null,
    pendingSync: event.pendingSync ?? false,
    googleUpdatedAt: event.googleUpdatedAt ?? null
  }
}

function loadEvents(): CalendarEvent[] {
  return readJsonFile<CalendarEvent[]>(eventsFile(), []).map(normalizeEvent)
}

function saveEvents(events: CalendarEvent[]): void {
  writeJsonFile(eventsFile(), events)
}

function mustFindEvent(events: CalendarEvent[], id: string): CalendarEvent {
  const event = events.find((e) => e.id === id)
  if (!event) throw new Error(`Calendar event not found: ${id}`)
  return event
}

// ---- Calendars ----

export function listCalendars(): CalendarCollection[] {
  return loadCalendars().sort((a, b) => a.order - b.order)
}

export function findCalendar(id: string): CalendarCollection | null {
  return loadCalendars().find((calendar) => calendar.id === id) ?? null
}

export function createLocalCalendar(name: string, color: string): CalendarCollection {
  const calendars = loadCalendars()
  const now = Date.now()
  const calendar: CalendarCollection = {
    id: randomUUID(),
    googleId: null,
    name: name.trim() || 'Untitled calendar',
    color,
    visible: true,
    readOnly: false,
    primary: false,
    source: 'local',
    order: calendars.length,
    createdAt: now,
    updatedAt: now
  }
  calendars.push(calendar)
  saveCalendars(calendars)
  return calendar
}

export function updateCalendar(id: string, patch: { name?: string; color?: string; visible?: boolean }): CalendarCollection {
  const calendars = loadCalendars()
  const calendar = calendars.find((c) => c.id === id)
  if (!calendar) throw new Error(`Calendar not found: ${id}`)
  // A Google calendar's name lives upstream — renaming it locally would silently
  // diverge on the next sync, so only the color and visibility are ours to change.
  if (patch.name !== undefined && calendar.source === 'local') calendar.name = patch.name.trim() || calendar.name
  if (patch.color !== undefined) calendar.color = patch.color
  if (patch.visible !== undefined) calendar.visible = patch.visible
  calendar.updatedAt = Date.now()
  saveCalendars(calendars)
  return calendar
}

/** Deletes a local calendar and everything on it. The bootstrap calendar can't
 *  be removed, so there's always somewhere to put a new event. */
export function deleteLocalCalendar(id: string): void {
  if (id === LOCAL_CALENDAR_ID) throw new Error('The default calendar cannot be deleted')
  const calendar = findCalendar(id)
  if (!calendar || calendar.source !== 'local') throw new Error(`Not a local calendar: ${id}`)
  saveCalendars(loadCalendars().filter((c) => c.id !== id))
  saveEvents(loadEvents().filter((event) => event.calendarId !== id))
}

/** Mirror the account's calendar list. Local color/visibility choices survive,
 *  because those are the user's preferences about a calendar, not Google's data. */
export function replaceGoogleCalendars(
  remote: { googleId: string; name: string; color: string; readOnly: boolean; primary: boolean }[]
): CalendarCollection[] {
  const calendars = loadCalendars()
  const now = Date.now()
  const seen = new Set<string>()

  remote.forEach((entry, index) => {
    const id = googleCollectionId(entry.googleId)
    seen.add(id)
    const existing = calendars.find((calendar) => calendar.id === id)
    if (existing) {
      existing.name = entry.name
      existing.readOnly = entry.readOnly
      existing.primary = entry.primary
      existing.updatedAt = now
    } else {
      calendars.push({
        id,
        googleId: entry.googleId,
        name: entry.name,
        color: entry.color,
        visible: true,
        readOnly: entry.readOnly,
        primary: entry.primary,
        source: 'google',
        // Google calendars sort after local ones.
        order: 100 + index,
        createdAt: now,
        updatedAt: now
      })
    }
  })

  // A calendar the user unsubscribed from upstream shouldn't linger here.
  const dropped = calendars.filter((c) => c.source === 'google' && !seen.has(c.id)).map((c) => c.id)
  const kept = calendars.filter((c) => c.source !== 'google' || seen.has(c.id))
  saveCalendars(kept)
  if (dropped.length > 0) {
    saveEvents(loadEvents().filter((event) => !dropped.includes(event.calendarId)))
  }
  return kept.sort((a, b) => a.order - b.order)
}

// ---- Events ----

export function listEvents(): CalendarEvent[] {
  return loadEvents()
}

export function findEvent(id: string): CalendarEvent | null {
  return loadEvents().find((event) => event.id === id) ?? null
}

export function createEvent(input: CalendarEventFormInput): CalendarEvent {
  const calendar = findCalendar(input.calendarId)
  if (!calendar) throw new Error(`Calendar not found: ${input.calendarId}`)
  if (calendar.readOnly) throw new Error(`Calendar is read-only: ${calendar.name}`)

  const now = Date.now()
  const event: CalendarEvent = {
    id: randomUUID(),
    calendarId: input.calendarId,
    source: calendar.source,
    googleEventId: null,
    recurringEventId: null,
    title: input.title.trim() || 'Untitled event',
    description: input.description,
    location: input.location,
    allDay: input.allDay,
    startMs: input.startMs,
    endMs: Math.max(input.startMs, input.endMs),
    recurrence: input.recurrence,
    reminderMinutes: [...new Set(input.reminderMinutes)].sort((a, b) => a - b),
    color: input.color,
    taskIds: [...new Set(input.taskIds)],
    // Events on a Google calendar start out un-pushed; the caller pushes and
    // then calls markEventSynced. If that push fails they stay pending and get
    // retried on the next sync.
    pendingSync: calendar.source === 'google',
    googleUpdatedAt: null,
    firedReminders: [],
    createdAt: now,
    updatedAt: now
  }
  const events = loadEvents()
  events.push(event)
  saveEvents(events)
  return event
}

export function updateEvent(id: string, patch: CalendarEventFormInput): CalendarEvent {
  const events = loadEvents()
  const event = mustFindEvent(events, id)
  const targetCalendar = findCalendar(patch.calendarId)
  if (!targetCalendar) throw new Error(`Calendar not found: ${patch.calendarId}`)
  if (targetCalendar.readOnly) throw new Error(`Calendar is read-only: ${targetCalendar.name}`)

  const startMoved = event.startMs !== patch.startMs
  event.calendarId = patch.calendarId
  event.title = patch.title.trim() || event.title
  event.description = patch.description
  event.location = patch.location
  event.allDay = patch.allDay
  event.startMs = patch.startMs
  event.endMs = Math.max(patch.startMs, patch.endMs)
  event.recurrence = patch.recurrence
  event.reminderMinutes = [...new Set(patch.reminderMinutes)].sort((a, b) => a - b)
  event.color = patch.color
  event.taskIds = [...new Set(patch.taskIds)]
  // Reminders are keyed by occurrence start, so moving the event makes the old
  // "already notified" record meaningless and the new time gets its own reminder.
  if (startMoved) event.firedReminders = []
  if (event.googleEventId !== null || targetCalendar.source === 'google') event.pendingSync = true
  event.updatedAt = Date.now()
  saveEvents(events)
  return event
}

/** Move just the times — used by drag-to-reschedule on the grid. */
/**
 * Move just the times — used by drag-to-reschedule on the grid.
 *
 * Dragging a repeating event moves the whole series, which is what "this weekly
 * standup is on Tuesdays now" means. That only works if the weekday list moves
 * with it: a weekly rule pinned to BYDAY=WE would otherwise snap the event
 * straight back to Wednesday on the next render, making the drag look broken.
 */
export function moveEvent(id: string, startMs: number, endMs: number): CalendarEvent {
  const events = loadEvents()
  const event = mustFindEvent(events, id)

  const dayShift = Math.round((startOfDay(startMs) - startOfDay(event.startMs)) / DAY_MS)
  if (event.recurrence && event.recurrence.freq === 'weekly' && event.recurrence.daysOfWeek.length > 0 && dayShift !== 0) {
    event.recurrence = {
      ...event.recurrence,
      daysOfWeek: [...new Set(event.recurrence.daysOfWeek.map((day) => (((day + dayShift) % 7) + 7) % 7))].sort(
        (a, b) => a - b
      )
    }
  }

  event.startMs = startMs
  event.endMs = Math.max(startMs, endMs)
  event.firedReminders = []
  if (event.googleEventId !== null) event.pendingSync = true
  event.updatedAt = Date.now()
  saveEvents(events)
  return event
}

export function deleteEvent(id: string): void {
  saveEvents(loadEvents().filter((event) => event.id !== id))
}

export function markEventSynced(id: string, googleEventId: string, googleUpdatedAt: number | null): void {
  const events = loadEvents()
  const event = events.find((e) => e.id === id)
  if (!event) return
  event.googleEventId = googleEventId
  event.googleUpdatedAt = googleUpdatedAt
  event.pendingSync = false
  saveEvents(events)
}

export function listPendingSyncEvents(): CalendarEvent[] {
  return loadEvents().filter((event) => event.pendingSync)
}

/** How long a fired-reminder record is kept. Long enough that a clock nudge or a
 *  slow tick can't re-fire a reminder, short enough that the list stays small on
 *  an event recurring daily for years. */
const FIRED_REMINDER_TTL_MS = 3 * 24 * 60 * 60 * 1000

export function reminderKey(occurrenceStartMs: number, minutes: number): string {
  return `${occurrenceStartMs}:${minutes}`
}

export function markReminderFired(id: string, occurrenceStartMs: number, minutes: number): void {
  const events = loadEvents()
  const event = events.find((e) => e.id === id)
  if (!event) return
  const key = reminderKey(occurrenceStartMs, minutes)
  if (event.firedReminders.includes(key)) return
  const cutoff = Date.now() - FIRED_REMINDER_TTL_MS
  // The cutoff is applied to the incoming key too, not just the stored ones, so
  // "every entry is within the TTL" actually holds. The watcher never fires a
  // reminder more than a few minutes late (see MISSED_REMINDER_GRACE_MS), so a
  // key old enough to be dropped here could only come from a misuse of this
  // function — and dropping it is harmless, because that same grace window
  // stops the stale reminder from being notified in the first place.
  event.firedReminders = [...event.firedReminders, key].filter(
    (entry) => Number(entry.split(':')[0]) >= cutoff
  )
  saveEvents(events)
}

// ---- Google sync ----

/** Upstream instance, already mapped out of Google's JSON shape. */
export type GoogleEventInstance = {
  googleEventId: string
  recurringEventId: string | null
  title: string
  description: string
  location: string
  allDay: boolean
  startMs: number
  endMs: number
  reminderMinutes: number[]
  googleUpdatedAt: number | null
  /** Google's own event colorId, mapped to one of our palette keys (or null). */
  color: string | null
  cancelled: boolean
}

/**
 * Reconcile one Google calendar's events for a time window.
 *
 * Upstream is authoritative inside the window: instances are upserted by their
 * Google id, and anything of ours that Google no longer has is dropped. Two
 * things are deliberately spared — events with `pendingSync` (a local edit that
 * hasn't been pushed yet, which a prune would silently discard) and events
 * outside the window (which this sync simply didn't ask about).
 */
export function applyGoogleSync(
  calendarId: string,
  instances: GoogleEventInstance[],
  windowStartMs: number,
  windowEndMs: number
): void {
  const events = loadEvents()
  const now = Date.now()
  const byGoogleId = new Map<string, CalendarEvent>()
  for (const event of events) {
    if (event.calendarId === calendarId && event.googleEventId) byGoogleId.set(event.googleEventId, event)
  }

  const seen = new Set<string>()
  for (const instance of instances) {
    if (instance.cancelled) continue
    seen.add(instance.googleEventId)
    const existing = byGoogleId.get(instance.googleEventId)

    if (existing) {
      // A local edit waiting to be pushed wins until the push resolves it —
      // otherwise the pull would overwrite the user's unsaved change.
      if (existing.pendingSync) continue
      const startMoved = existing.startMs !== instance.startMs
      existing.title = instance.title
      existing.description = instance.description
      existing.location = instance.location
      existing.allDay = instance.allDay
      existing.startMs = instance.startMs
      existing.endMs = instance.endMs
      existing.recurringEventId = instance.recurringEventId
      existing.reminderMinutes = instance.reminderMinutes
      existing.googleUpdatedAt = instance.googleUpdatedAt
      if (instance.color !== null) existing.color = instance.color
      if (startMoved) existing.firedReminders = []
      existing.updatedAt = now
    } else {
      events.push({
        id: randomUUID(),
        calendarId,
        source: 'google',
        googleEventId: instance.googleEventId,
        recurringEventId: instance.recurringEventId,
        title: instance.title,
        description: instance.description,
        location: instance.location,
        allDay: instance.allDay,
        startMs: instance.startMs,
        endMs: instance.endMs,
        // Instances arrive pre-expanded from Google, so each row is a one-off
        // as far as this app's own recurrence engine is concerned.
        recurrence: null,
        reminderMinutes: instance.reminderMinutes,
        color: instance.color,
        taskIds: [],
        pendingSync: false,
        googleUpdatedAt: instance.googleUpdatedAt,
        firedReminders: [],
        createdAt: now,
        updatedAt: now
      })
    }
  }

  const kept = events.filter((event) => {
    if (event.calendarId !== calendarId || event.source !== 'google') return true
    if (event.pendingSync) return true
    if (!event.googleEventId) return true
    if (seen.has(event.googleEventId)) return true
    // Only prune what this sync actually covered.
    const overlapsWindow = event.startMs < windowEndMs && event.endMs > windowStartMs
    return !overlapsWindow
  })

  saveEvents(kept)
}

/** Drop every trace of the connected account, leaving local calendars intact. */
export function clearGoogleCalendarData(): void {
  saveCalendars(loadCalendars().filter((calendar) => calendar.source !== 'google'))
  saveEvents(loadEvents().filter((event) => event.source !== 'google'))
  writeJsonFile(googleStateFile(), { account: null, lastSyncedAt: null })
}

// ---- Persisted Google connection state (never the tokens — see googleCalendar.ts) ----

type StoredGoogleState = {
  account: string | null
  lastSyncedAt: number | null
}

export function getStoredGoogleState(): StoredGoogleState {
  return readJsonFile<StoredGoogleState>(googleStateFile(), { account: null, lastSyncedAt: null })
}

export function setStoredGoogleState(patch: Partial<StoredGoogleState>): StoredGoogleState {
  const merged = { ...getStoredGoogleState(), ...patch }
  writeJsonFile(googleStateFile(), merged)
  return merged
}

export type GoogleStateSnapshot = Pick<GoogleCalendarState, 'account' | 'lastSyncedAt'>

// ---- Export / import ----

export function restoreCalendarData(calendars: CalendarCollection[], events: CalendarEvent[]): void {
  // A bundle from another machine can carry Google rows, but its tokens can't
  // come with it — importing those would show events this install can't refresh
  // or write to. Local calendars are the portable part.
  saveCalendars(calendars.filter((calendar) => calendar.source !== 'google'))
  saveEvents(events.filter((event) => event.source !== 'google'))
}
