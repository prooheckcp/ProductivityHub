import type { Alarm, CalendarCollection, CalendarEvent, CalendarSource, Task, TaskPriority } from '@shared/types'
import { calendarColorHex } from '@shared/calendarColors'
import { expandOccurrences } from '@shared/calendarRecurrence'

export const DAY_MS = 24 * 60 * 60 * 1000
export const MINUTES_PER_DAY = 24 * 60

/** 0 = Sunday, matching the weekday labels the alarms feature already uses. */
export const WEEK_STARTS_ON = 0

export const WEEKDAY_LABELS = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat']

export type CalendarViewMode = 'month' | 'week' | 'day' | 'agenda'

export const CALENDAR_VIEWS: CalendarViewMode[] = ['month', 'week', 'day', 'agenda']

// ---- Day arithmetic ----
// All of it goes through the local Date constructor rather than millisecond
// offsets, so a day that is 23 or 25 hours long (DST) still lands on midnight.

export function startOfDay(ms: number): number {
  const date = new Date(ms)
  return new Date(date.getFullYear(), date.getMonth(), date.getDate()).getTime()
}

export function addDays(ms: number, days: number): number {
  const date = new Date(ms)
  return new Date(
    date.getFullYear(),
    date.getMonth(),
    date.getDate() + days,
    date.getHours(),
    date.getMinutes(),
    date.getSeconds(),
    date.getMilliseconds()
  ).getTime()
}

export function addMonths(ms: number, months: number): number {
  const date = new Date(ms)
  // Clamp to the last day of the target month so navigating from Jan 31 lands on
  // Feb 28 instead of skipping into March.
  const targetMonthLength = new Date(date.getFullYear(), date.getMonth() + months + 1, 0).getDate()
  return new Date(
    date.getFullYear(),
    date.getMonth() + months,
    Math.min(date.getDate(), targetMonthLength),
    date.getHours(),
    date.getMinutes()
  ).getTime()
}

export function startOfWeek(ms: number): number {
  const date = new Date(startOfDay(ms))
  const shift = (date.getDay() - WEEK_STARTS_ON + 7) % 7
  return addDays(date.getTime(), -shift)
}

export function startOfMonth(ms: number): number {
  const date = new Date(ms)
  return new Date(date.getFullYear(), date.getMonth(), 1).getTime()
}

/** A specific hour on a given day, DST-safe. */
export function atHour(dayStartMs: number, hour: number): number {
  const date = new Date(dayStartMs)
  return new Date(date.getFullYear(), date.getMonth(), date.getDate(), hour).getTime()
}

export function isSameDay(a: number, b: number): boolean {
  return startOfDay(a) === startOfDay(b)
}

export function isToday(ms: number): boolean {
  return isSameDay(ms, Date.now())
}

/** The 6-week block a month view draws: whole weeks, so every row is 7 cells.
 *  Always six rows, so the grid doesn't change height as months change. */
export function monthGridStart(anchorMs: number): number {
  return startOfWeek(startOfMonth(anchorMs))
}

export const MONTH_GRID_WEEKS = 6

/** The span a view needs loaded. Slightly wider than what's drawn so a
 *  multi-day event straddling the edge still resolves. */
export function viewWindow(view: CalendarViewMode, anchorMs: number): { startMs: number; endMs: number } {
  switch (view) {
    case 'month': {
      const start = monthGridStart(anchorMs)
      return { startMs: start, endMs: addDays(start, MONTH_GRID_WEEKS * 7) }
    }
    case 'week': {
      const start = startOfWeek(anchorMs)
      return { startMs: start, endMs: addDays(start, 7) }
    }
    case 'day': {
      const start = startOfDay(anchorMs)
      return { startMs: start, endMs: addDays(start, 1) }
    }
    case 'agenda': {
      // Agenda looks forward, which is what a schedule list is for.
      const start = startOfDay(anchorMs)
      return { startMs: start, endMs: addDays(start, 30) }
    }
  }
}

export function stepAnchor(view: CalendarViewMode, anchorMs: number, direction: -1 | 1): number {
  switch (view) {
    case 'month':
      return addMonths(anchorMs, direction)
    case 'week':
      return addDays(anchorMs, 7 * direction)
    case 'day':
      return addDays(anchorMs, direction)
    case 'agenda':
      return addDays(anchorMs, 30 * direction)
  }
}

// ---- Formatting ----

export function formatTime(ms: number): string {
  return new Date(ms).toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' })
}

/** Drops ":00" so a 9am event reads "9 AM" like Google's grid, but keeps 9:30. */
export function formatTimeCompact(ms: number): string {
  const date = new Date(ms)
  return date.getMinutes() === 0
    ? date.toLocaleTimeString(undefined, { hour: 'numeric' })
    : date.toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' })
}

export function formatViewTitle(view: CalendarViewMode, anchorMs: number): string {
  const date = new Date(anchorMs)
  if (view === 'month') return date.toLocaleDateString(undefined, { month: 'long', year: 'numeric' })
  if (view === 'day') {
    return date.toLocaleDateString(undefined, { weekday: 'long', month: 'long', day: 'numeric', year: 'numeric' })
  }
  const start = view === 'week' ? startOfWeek(anchorMs) : startOfDay(anchorMs)
  const end = view === 'week' ? addDays(start, 6) : addDays(start, 29)
  const startDate = new Date(start)
  const endDate = new Date(end)
  const sameMonth = startDate.getMonth() === endDate.getMonth() && startDate.getFullYear() === endDate.getFullYear()
  if (sameMonth) {
    return `${startDate.toLocaleDateString(undefined, { month: 'long', day: 'numeric' })} – ${endDate.getDate()}, ${endDate.getFullYear()}`
  }
  return `${startDate.toLocaleDateString(undefined, { month: 'short', day: 'numeric' })} – ${endDate.toLocaleDateString(undefined, { month: 'short', day: 'numeric', year: 'numeric' })}`
}

export function formatDayHeading(ms: number): string {
  const date = new Date(ms)
  if (isToday(ms)) return `Today · ${date.toLocaleDateString(undefined, { weekday: 'long', month: 'long', day: 'numeric' })}`
  return date.toLocaleDateString(undefined, { weekday: 'long', month: 'long', day: 'numeric' })
}

// ---- Unified timeline items ----

/** Everything the grid can draw. Alarms ride alongside real events so the tab
 *  answers "what is happening today" in one place, which is the whole point of
 *  showing them here — they're read-only, owned by the Alarms page. */
export type CalendarItemSource = CalendarSource | 'alarm' | 'task'

export type CalendarItem = {
  /** Unique per occurrence, so recurring events get one key per instance. */
  key: string
  source: CalendarItemSource
  title: string
  startMs: number
  endMs: number
  allDay: boolean
  colorHex: string
  location: string
  /** null for alarms, which have no calendar event behind them. */
  eventId: string | null
  calendarId: string | null
  /** Alarms and read-only Google calendars can't be edited from here. */
  readOnly: boolean
  /** A local edit that hasn't reached Google yet. */
  pendingSync: boolean
  recurring: boolean
  /** For alarms: the id on the Alarms page, so a click can jump there. */
  alarmId: string | null
  /** For task deadlines: the task it came from, so a click can open it. */
  taskId: string | null
  /** Finished task deadlines stay on the grid but are drawn as done. */
  done: boolean
  /** Set only on the copy being dragged, so it can render as lifted. */
  dragging?: boolean
}

function eventColorHex(event: CalendarEvent, calendar: CalendarCollection | undefined): string {
  return calendarColorHex(event.color ?? calendar?.color)
}

/** Events (expanded to occurrences) that overlap the window, for visible calendars. */
export function buildEventItems(
  events: CalendarEvent[],
  calendars: CalendarCollection[],
  windowStartMs: number,
  windowEndMs: number
): CalendarItem[] {
  const byId = new Map(calendars.map((calendar) => [calendar.id, calendar]))
  const items: CalendarItem[] = []

  for (const event of events) {
    const calendar = byId.get(event.calendarId)
    // An event whose calendar is gone or hidden simply isn't drawn.
    if (!calendar || !calendar.visible) continue

    for (const occurrence of expandOccurrences(event, windowStartMs, windowEndMs)) {
      items.push({
        key: occurrence.key,
        source: event.source,
        title: event.title,
        startMs: occurrence.startMs,
        endMs: occurrence.endMs,
        allDay: event.allDay,
        colorHex: eventColorHex(event, calendar),
        location: event.location,
        eventId: event.id,
        calendarId: event.calendarId,
        readOnly: calendar.readOnly,
        pendingSync: event.pendingSync,
        recurring: event.recurrence !== null || event.recurringEventId !== null,
        alarmId: null,
        taskId: null,
        done: false
      })
    }
  }
  return items
}

/** How long an alarm's block is drawn as. An alarm is an instant, but a
 *  zero-height block would be invisible on the time grid. */
const ALARM_BLOCK_MS = 30 * 60 * 1000

/** Alarm rings inside the window, as read-only items. */
export function buildAlarmItems(alarms: Alarm[], windowStartMs: number, windowEndMs: number): CalendarItem[] {
  const items: CalendarItem[] = []
  const now = Date.now()

  for (const alarm of alarms) {
    if (!alarm.enabled) continue
    const days = alarm.daysOfWeek.length > 0 ? alarm.daysOfWeek : [0, 1, 2, 3, 4, 5, 6]

    for (let dayStart = startOfDay(windowStartMs); dayStart < windowEndMs; dayStart = addDays(dayStart, 1)) {
      const day = new Date(dayStart)
      if (!days.includes(day.getDay())) continue
      const ring = new Date(day.getFullYear(), day.getMonth(), day.getDate(), alarm.hour, alarm.minute).getTime()
      if (ring < windowStartMs || ring >= windowEndMs) continue
      // A one-time alarm only has one ring left in it, so drawing it on every
      // matching weekday would promise repeats that will never happen.
      if (alarm.repeat === 'once' && ring < now) continue

      items.push({
        key: `alarm:${alarm.id}:${ring}`,
        source: 'alarm',
        title: alarm.name,
        startMs: ring,
        endMs: ring + ALARM_BLOCK_MS,
        allDay: false,
        colorHex: calendarColorHex('amber'),
        location: '',
        eventId: null,
        calendarId: null,
        readOnly: true,
        pendingSync: false,
        recurring: alarm.repeat === 'weekly',
        alarmId: alarm.id,
        taskId: null,
        done: false
      })

      if (alarm.repeat === 'once') break
    }
  }
  return items
}

/** How long a task-deadline block is drawn as. A deadline is an instant, same
 *  as an alarm ring — it needs a height to be visible on the time grid. */
const TASK_BLOCK_MS = 30 * 60 * 1000

// Deadlines are colour-coded by urgency rather than taking one flat colour:
// the whole reason to put them on the calendar is to see what's about to bite.
const TASK_PRIORITY_COLOR: Record<TaskPriority, string> = {
  urgent: 'red',
  high: 'orange',
  medium: 'blue',
  low: 'slate'
}

/** Task deadlines falling inside the window, as read-only items. */
export function buildTaskItems(tasks: Task[], windowStartMs: number, windowEndMs: number): CalendarItem[] {
  const items: CalendarItem[] = []
  for (const task of tasks) {
    if (task.deadline === null) continue
    if (task.deadline < windowStartMs || task.deadline >= windowEndMs) continue
    items.push({
      key: `task:${task.id}`,
      source: 'task',
      title: task.name,
      startMs: task.deadline,
      endMs: task.deadline + TASK_BLOCK_MS,
      allDay: false,
      colorHex: calendarColorHex(TASK_PRIORITY_COLOR[task.priority]),
      location: '',
      eventId: null,
      calendarId: null,
      // Rescheduling a deadline is a To-Do decision with its own side effects
      // (recurrence, notifications), so the calendar shows it but doesn't own it.
      readOnly: true,
      pendingSync: false,
      recurring: task.recurrence !== null,
      alarmId: null,
      taskId: task.id,
      done: task.status === 'finished'
    })
  }
  return items
}

// ---- Per-day bucketing ----

export function itemsOnDay(items: CalendarItem[], dayStartMs: number): CalendarItem[] {
  const dayEnd = addDays(dayStartMs, 1)
  return items
    .filter((item) => item.startMs < dayEnd && item.endMs > dayStartMs)
    .sort((a, b) => {
      // All-day first, then chronological — the order Google uses.
      if (a.allDay !== b.allDay) return a.allDay ? -1 : 1
      return a.startMs - b.startMs || a.title.localeCompare(b.title)
    })
}

/** True when the item covers the whole of this day, so a time label is noise. */
export function spansWholeDay(item: CalendarItem, dayStartMs: number): boolean {
  return item.allDay || (item.startMs <= dayStartMs && item.endMs >= addDays(dayStartMs, 1))
}

// ---- Time-grid layout ----

export type PositionedItem = {
  item: CalendarItem
  /** Percentages of the day column, so the grid scales with its own height. */
  topPct: number
  heightPct: number
  /** Side-by-side placement for items that overlap in time. */
  column: number
  columns: number
}

/** Smallest block height, as a share of the day. Without a floor, a 5-minute
 *  event renders as an unreadable sliver. */
const MIN_HEIGHT_PCT = (20 / MINUTES_PER_DAY) * 100

/**
 * Place a day's timed items, splitting overlapping ones into side-by-side
 * columns the way Google's day/week grid does.
 *
 * Items are swept in start order and grouped into clusters of transitively
 * overlapping blocks; each cluster is then packed into the fewest columns that
 * keep its members from sharing space. Every member of a cluster reports the
 * cluster's column count, so their widths line up.
 */
export function layoutDayItems(items: CalendarItem[], dayStartMs: number): PositionedItem[] {
  const dayEndMs = addDays(dayStartMs, 1)
  const timed = items
    .filter((item) => !spansWholeDay(item, dayStartMs))
    .sort((a, b) => a.startMs - b.startMs || b.endMs - a.endMs)

  const positioned: PositionedItem[] = []
  let cluster: PositionedItem[] = []
  let clusterEnd = -Infinity
  // Per-column running end time, so a block can reuse a column that has freed up.
  let columnEnds: number[] = []

  const flush = (): void => {
    const columns = columnEnds.length || 1
    for (const entry of cluster) entry.columns = columns
    positioned.push(...cluster)
    cluster = []
    columnEnds = []
    clusterEnd = -Infinity
  }

  for (const item of timed) {
    const start = Math.max(item.startMs, dayStartMs)
    const end = Math.min(Math.max(item.endMs, start + 60_000), dayEndMs)

    // No overlap with anything in the current cluster — that cluster is done.
    if (start >= clusterEnd && cluster.length > 0) flush()

    let column = columnEnds.findIndex((columnEnd) => columnEnd <= start)
    if (column === -1) {
      column = columnEnds.length
      columnEnds.push(end)
    } else {
      columnEnds[column] = end
    }

    const topPct = ((start - dayStartMs) / DAY_MS) * 100
    const heightPct = Math.max(MIN_HEIGHT_PCT, ((end - start) / DAY_MS) * 100)
    cluster.push({ item, topPct, heightPct: Math.min(heightPct, 100 - topPct), column, columns: 1 })
    clusterEnd = Math.max(clusterEnd, end)
  }
  if (cluster.length > 0) flush()

  return positioned
}

/** Items to show in a day's all-day strip. */
export function allDayItems(items: CalendarItem[], dayStartMs: number): CalendarItem[] {
  return items.filter((item) => spansWholeDay(item, dayStartMs))
}

/** Snap a timestamp to the nearest slot, for click-to-create on the grid. */
export function snapToSlot(ms: number, slotMinutes = 30): number {
  const slotMs = slotMinutes * 60_000
  return Math.round(ms / slotMs) * slotMs
}
