import type { CalendarEvent, CalendarRecurrence, CalendarRecurrenceFreq } from './types'

// Recurrence lives in `shared` because two very different callers need the exact
// same answer: the renderer (drawing occurrences on the grid) and the main
// process (firing reminder notifications for them). If they disagreed, an event
// would render on a day it never notifies for.
//
// Only events this app owns are expanded here. Google's recurring events are
// fetched with `singleEvents=true`, so they arrive already expanded — one stored
// row per instance — and never reach this code.

export const DAY_MS = 24 * 60 * 60 * 1000

// Hard stops so a malformed or open-ended rule can't spin forever. An unbounded
// daily event started 25 years ago costs ~9k cheap Date constructions to walk
// up to today, which is fine; these just bound the pathological cases.
const MAX_ITERATIONS = 20_000
const MAX_OCCURRENCES = 5_000

export const WEEKDAY_SHORT = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat']
const RRULE_DAYS = ['SU', 'MO', 'TU', 'WE', 'TH', 'FR', 'SA']

/** One concrete instance of an event on the timeline. */
export type CalendarOccurrence = {
  /** Stable identity for React keys and reminder bookkeeping. */
  key: string
  eventId: string
  startMs: number
  /** Exclusive. */
  endMs: number
}

export function emptyCalendarRecurrence(freq: CalendarRecurrenceFreq = 'weekly'): CalendarRecurrence {
  return { freq, interval: 1, daysOfWeek: [], count: 0, untilMs: null }
}

function normalize(recurrence: CalendarRecurrence): CalendarRecurrence {
  return {
    freq: recurrence.freq,
    interval: Math.max(1, Math.round(recurrence.interval || 1)),
    daysOfWeek: [...new Set(recurrence.daysOfWeek.filter((d) => d >= 0 && d <= 6))].sort((a, b) => a - b),
    count: Math.max(0, Math.round(recurrence.count || 0)),
    untilMs: recurrence.untilMs
  }
}

/** Rebuild a timestamp on a different calendar day, keeping the original
 *  wall-clock time. Going through the local Date constructor (rather than adding
 *  fixed millisecond offsets) is what keeps a 9am event at 9am across a DST
 *  boundary instead of drifting to 8am or 10am. */
function atSameTimeOfDay(reference: Date, year: number, month: number, day: number): Date {
  return new Date(
    year,
    month,
    day,
    reference.getHours(),
    reference.getMinutes(),
    reference.getSeconds(),
    reference.getMilliseconds()
  )
}

/** Candidate start times in ascending order, ignoring COUNT/UNTIL (the caller
 *  applies those, because COUNT is measured from the series start rather than
 *  from the visible window). */
function* candidateStarts(recurrence: CalendarRecurrence, start: Date): Generator<number> {
  const { freq, interval, daysOfWeek } = recurrence

  if (freq === 'daily') {
    for (let i = 0; i < MAX_ITERATIONS; i++) {
      yield atSameTimeOfDay(start, start.getFullYear(), start.getMonth(), start.getDate() + i * interval).getTime()
    }
    return
  }

  if (freq === 'weekly') {
    // No explicit weekdays means "the day the series starts on".
    const days = daysOfWeek.length > 0 ? daysOfWeek : [start.getDay()]
    // Anchor on the Sunday of the start's own week so BYDAY entries earlier in
    // the week than the start day land on the right dates.
    const weekAnchor = start.getDate() - start.getDay()
    for (let week = 0; week * days.length < MAX_ITERATIONS; week++) {
      for (const day of days) {
        const candidate = atSameTimeOfDay(
          start,
          start.getFullYear(),
          start.getMonth(),
          weekAnchor + week * interval * 7 + day
        ).getTime()
        // A BYDAY before the start weekday in week 0 would predate the series.
        if (candidate < start.getTime()) continue
        yield candidate
      }
    }
    return
  }

  if (freq === 'monthly') {
    const dayOfMonth = start.getDate()
    for (let i = 0; i < MAX_ITERATIONS; i++) {
      const target = new Date(start.getFullYear(), start.getMonth() + i * interval, 1)
      // Skip months with no such day — the 31st simply doesn't happen in
      // February, which is also how Google treats BYMONTHDAY.
      const daysInMonth = new Date(target.getFullYear(), target.getMonth() + 1, 0).getDate()
      if (dayOfMonth > daysInMonth) continue
      yield atSameTimeOfDay(start, target.getFullYear(), target.getMonth(), dayOfMonth).getTime()
    }
    return
  }

  // yearly
  const month = start.getMonth()
  const dayOfMonth = start.getDate()
  for (let i = 0; i < MAX_ITERATIONS; i++) {
    const year = start.getFullYear() + i * interval
    // Feb 29 only exists in leap years; skip the rest rather than sliding to Mar 1.
    if (new Date(year, month + 1, 0).getDate() < dayOfMonth) continue
    yield atSameTimeOfDay(start, year, month, dayOfMonth).getTime()
  }
}

/**
 * Every occurrence of `event` that overlaps `[windowStartMs, windowEndMs)`.
 *
 * Overlap (not containment) is the test, so a multi-day event still shows up on
 * a week that contains only its middle.
 */
export function expandOccurrences(
  event: Pick<CalendarEvent, 'id' | 'startMs' | 'endMs' | 'recurrence'>,
  windowStartMs: number,
  windowEndMs: number
): CalendarOccurrence[] {
  const duration = Math.max(0, event.endMs - event.startMs)
  const out: CalendarOccurrence[] = []

  if (!event.recurrence) {
    if (event.startMs < windowEndMs && event.startMs + duration > windowStartMs) {
      out.push({ key: `${event.id}:${event.startMs}`, eventId: event.id, startMs: event.startMs, endMs: event.endMs })
    }
    return out
  }

  const recurrence = normalize(event.recurrence)
  const untilMs = recurrence.untilMs ?? Infinity
  const maxOccurrences = recurrence.count > 0 ? Math.min(recurrence.count, MAX_OCCURRENCES) : MAX_OCCURRENCES

  let produced = 0
  for (const candidate of candidateStarts(recurrence, new Date(event.startMs))) {
    if (produced >= maxOccurrences || candidate > untilMs) break
    produced++
    // Candidates ascend, so the first one past the window ends the walk.
    if (candidate >= windowEndMs) break
    if (candidate + duration > windowStartMs) {
      out.push({ key: `${event.id}:${candidate}`, eventId: event.id, startMs: candidate, endMs: candidate + duration })
    }
  }
  return out
}

/** The first occurrence starting at or after `fromMs`, or null if the series is
 *  already over. Used by the reminder watcher, which only cares about what's next. */
export function nextOccurrenceAfter(
  event: Pick<CalendarEvent, 'id' | 'startMs' | 'endMs' | 'recurrence'>,
  fromMs: number
): CalendarOccurrence | null {
  if (!event.recurrence) {
    return event.startMs >= fromMs
      ? { key: `${event.id}:${event.startMs}`, eventId: event.id, startMs: event.startMs, endMs: event.endMs }
      : null
  }
  const recurrence = normalize(event.recurrence)
  const duration = Math.max(0, event.endMs - event.startMs)
  const untilMs = recurrence.untilMs ?? Infinity
  const maxOccurrences = recurrence.count > 0 ? Math.min(recurrence.count, MAX_OCCURRENCES) : MAX_OCCURRENCES

  let produced = 0
  for (const candidate of candidateStarts(recurrence, new Date(event.startMs))) {
    if (produced >= maxOccurrences || candidate > untilMs) return null
    produced++
    if (candidate >= fromMs) {
      return { key: `${event.id}:${candidate}`, eventId: event.id, startMs: candidate, endMs: candidate + duration }
    }
  }
  return null
}

// ---- RRULE conversion (for pushing our events up to Google) ----

function toRRuleUntil(ms: number): string {
  return `${new Date(ms).toISOString().replace(/[-:]/g, '').replace(/\.\d{3}/, '')}`
}

/** The `recurrence` array Google's API expects. Returns [] for a one-off. */
export function toRRuleLines(recurrence: CalendarRecurrence | null): string[] {
  if (!recurrence) return []
  const rule = normalize(recurrence)
  const parts = [`FREQ=${rule.freq.toUpperCase()}`]
  if (rule.interval > 1) parts.push(`INTERVAL=${rule.interval}`)
  if (rule.freq === 'weekly' && rule.daysOfWeek.length > 0) {
    parts.push(`BYDAY=${rule.daysOfWeek.map((day) => RRULE_DAYS[day]).join(',')}`)
  }
  // COUNT and UNTIL are mutually exclusive in RFC 5545; COUNT wins here because
  // the form only ever sets one of them.
  if (rule.count > 0) parts.push(`COUNT=${rule.count}`)
  else if (rule.untilMs !== null) parts.push(`UNTIL=${toRRuleUntil(rule.untilMs)}`)
  return [`RRULE:${parts.join(';')}`]
}

/** Human-readable summary for chips and list rows, e.g. "Every 2 weeks on Mon, Wed". */
export function describeCalendarRecurrence(recurrence: CalendarRecurrence | null): string {
  if (!recurrence) return 'Does not repeat'
  const rule = normalize(recurrence)
  const unit: Record<CalendarRecurrenceFreq, [string, string]> = {
    daily: ['day', 'days'],
    weekly: ['week', 'weeks'],
    monthly: ['month', 'months'],
    yearly: ['year', 'years']
  }
  const [singular, plural] = unit[rule.freq]
  let text = rule.interval === 1 ? `Every ${singular}` : `Every ${rule.interval} ${plural}`
  if (rule.freq === 'weekly' && rule.daysOfWeek.length > 0) {
    text += ` on ${rule.daysOfWeek.map((day) => WEEKDAY_SHORT[day]).join(', ')}`
  }
  if (rule.count > 0) text += `, ${rule.count} times`
  else if (rule.untilMs !== null) text += ` until ${new Date(rule.untilMs).toLocaleDateString()}`
  return text
}
