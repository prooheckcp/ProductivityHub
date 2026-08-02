import { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import type {
  CalendarCollection,
  CalendarEvent,
  CalendarEventFormInput,
  Category,
  GoogleCalendarState,
  Task
} from '@shared/types'

// A sync covers a fixed window (see main/calendarWindow.ts). Navigating outside
// it has to ask for that span explicitly, or the month would render empty with
// no explanation. Padded by a month either side so scrolling near the edge
// doesn't re-sync on every step.
const WINDOW_PAD_MS = 30 * 24 * 60 * 60 * 1000

export type CalendarState = ReturnType<typeof useCalendar>

export function useCalendar(windowStartMs: number, windowEndMs: number) {
  const [calendars, setCalendars] = useState<CalendarCollection[]>([])
  const [events, setEvents] = useState<CalendarEvent[]>([])
  const [google, setGoogle] = useState<GoogleCalendarState | null>(null)
  // Tasks power two things: deadline chips on the grid, and the picker that
  // links tasks to an event. Categories come along only to resolve a task's
  // project, so clicking a deadline can navigate to it.
  const [tasks, setTasks] = useState<Task[]>([])
  const [categories, setCategories] = useState<Category[]>([])
  const [loading, setLoading] = useState(true)
  const [error, setError] = useState<string | null>(null)

  // Windows already pulled from Google this session, so panning back and forth
  // over months that are already loaded doesn't re-request them.
  const syncedRange = useRef<{ startMs: number; endMs: number } | null>(null)

  const refresh = useCallback(async () => {
    const [calendarList, eventList, googleState, taskList, categoryList] = await Promise.all([
      window.api.calendar.calendars.list(),
      window.api.calendar.events.list(),
      window.api.calendar.google.getState(),
      window.api.todo.tasks.list(),
      window.api.todo.categories.list()
    ])
    setCalendars(calendarList)
    setEvents(eventList)
    setGoogle(googleState)
    setTasks(taskList)
    setCategories(categoryList)
    setLoading(false)
  }, [])

  useEffect(() => {
    void refresh()
  }, [refresh])

  // A background sync in main pulls changes nobody here asked for.
  useEffect(() => window.api.calendar.onChanged(() => void refresh()), [refresh])

  const runSync = useCallback(
    async (startMs: number, endMs: number) => {
      const state = await window.api.calendar.google.sync(startMs, endMs)
      setGoogle(state)
      if (state.message) setError(state.message)
      await refresh()
      return state
    },
    [refresh]
  )

  // Widen the synced range when the user navigates past what's been fetched.
  useEffect(() => {
    if (google?.status !== 'connected') return
    const covered = syncedRange.current
    if (covered && windowStartMs >= covered.startMs && windowEndMs <= covered.endMs) return

    const startMs = Math.min(windowStartMs - WINDOW_PAD_MS, covered?.startMs ?? Infinity)
    const endMs = Math.max(windowEndMs + WINDOW_PAD_MS, covered?.endMs ?? -Infinity)
    syncedRange.current = { startMs, endMs }
    void runSync(startMs, endMs)
  }, [google?.status, windowStartMs, windowEndMs, runSync])

  // ---- Events ----

  const createEvent = useCallback(async (input: CalendarEventFormInput) => {
    const event = await window.api.calendar.events.create(input)
    setEvents((prev) => [...prev, event])
    return event
  }, [])

  const updateEvent = useCallback(async (id: string, patch: CalendarEventFormInput) => {
    const event = await window.api.calendar.events.update(id, patch)
    setEvents((prev) => prev.map((entry) => (entry.id === id ? event : entry)))
    return event
  }, [])

  const moveEvent = useCallback(async (id: string, startMs: number, endMs: number) => {
    // Optimistic: a drag should track the pointer, not wait on a round trip
    // (which for a Google event includes a network call).
    setEvents((prev) => prev.map((entry) => (entry.id === id ? { ...entry, startMs, endMs } : entry)))
    const event = await window.api.calendar.events.move(id, startMs, endMs)
    setEvents((prev) => prev.map((entry) => (entry.id === id ? event : entry)))
    return event
  }, [])

  const removeEvent = useCallback(async (id: string) => {
    await window.api.calendar.events.remove(id)
    setEvents((prev) => prev.filter((entry) => entry.id !== id))
  }, [])

  // ---- Calendars ----

  const createCalendar = useCallback(async (name: string, color: string) => {
    const calendar = await window.api.calendar.calendars.create(name, color)
    setCalendars((prev) => [...prev, calendar])
    return calendar
  }, [])

  const updateCalendar = useCallback(
    async (id: string, patch: { name?: string; color?: string; visible?: boolean }) => {
      const calendar = await window.api.calendar.calendars.update(id, patch)
      setCalendars((prev) => prev.map((entry) => (entry.id === id ? calendar : entry)))
      // Hidden Google calendars aren't fetched, so switching one on has to pull
      // its events before anything appears.
      if (patch.visible === true && calendar.source === 'google' && syncedRange.current) {
        void runSync(syncedRange.current.startMs, syncedRange.current.endMs)
      }
      return calendar
    },
    [runSync]
  )

  const removeCalendar = useCallback(async (id: string) => {
    await window.api.calendar.calendars.remove(id)
    setCalendars((prev) => prev.filter((entry) => entry.id !== id))
    setEvents((prev) => prev.filter((entry) => entry.calendarId !== id))
  }, [])

  // ---- Google connection ----

  const connectGoogle = useCallback(async () => {
    setError(null)
    // The browser handoff can take a while; 'connecting' keeps the button honest.
    setGoogle((prev) => (prev ? { ...prev, status: 'connecting', message: null } : prev))
    const state = await window.api.calendar.google.connect()
    setGoogle(state)
    if (state.status === 'error' && state.message) setError(state.message)
    syncedRange.current = state.status === 'connected' ? { startMs: windowStartMs, endMs: windowEndMs } : null
    await refresh()
    return state
  }, [refresh, windowStartMs, windowEndMs])

  const disconnectGoogle = useCallback(async () => {
    const state = await window.api.calendar.google.disconnect()
    setGoogle(state)
    syncedRange.current = null
    await refresh()
    return state
  }, [refresh])

  const syncNow = useCallback(async () => {
    setError(null)
    const range = syncedRange.current ?? { startMs: windowStartMs, endMs: windowEndMs }
    syncedRange.current = range
    return runSync(range.startMs, range.endMs)
  }, [runSync, windowStartMs, windowEndMs])

  const setCredentials = useCallback(
    async (clientId: string, clientSecret: string) => {
      setError(null)
      try {
        const state = await window.api.calendar.google.setCredentials(clientId, clientSecret)
        setGoogle(state)
        return state
      } catch (caught) {
        const message = caught instanceof Error ? caught.message : String(caught)
        setError(message)
        return null
      }
    },
    []
  )

  const clearCredentials = useCallback(async () => {
    const state = await window.api.calendar.google.clearCredentials()
    setGoogle(state)
    return state
  }, [])

  /** Calendars an event can actually be created on. */
  const writableCalendars = useMemo(() => calendars.filter((calendar) => !calendar.readOnly), [calendars])

  return {
    calendars,
    writableCalendars,
    events,
    tasks,
    categories,
    google,
    loading,
    error,
    dismissError: useCallback(() => setError(null), []),
    refresh,
    createEvent,
    updateEvent,
    moveEvent,
    removeEvent,
    createCalendar,
    updateCalendar,
    removeCalendar,
    connectGoogle,
    disconnectGoogle,
    syncNow,
    setCredentials,
    clearCredentials
  }
}
