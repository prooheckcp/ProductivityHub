import type { AppDetailBucket, AppDetailRange, TimeDetail } from '../shared/types'

// The time-window breakdown shared by every "click a thing to see how its time
// spread out" view: apps, timers and coding languages. All three arrive as a
// list of intervals, so the bucketing, averaging and labelling live here once
// rather than being reimplemented per feature (which is how they'd drift).

const WEEKDAY_LABELS = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat']
const MONTH_LABELS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec']
const DAY_MS = 24 * 60 * 60 * 1000
const HOUR_MS = 60 * 60 * 1000

export type DetailInterval = { startedAt: number; endedAt: number }

export function startOfLocalDay(ms: number): number {
  const date = new Date(ms)
  date.setHours(0, 0, 0, 0)
  return date.getTime()
}

type Slice = { start: number; ms: number }

/** Split [startedAt, endedAt) into per-local-hour slices. */
function splitByHour(startedAt: number, endedAt: number): Slice[] {
  const slices: Slice[] = []
  let cursor = startedAt
  while (cursor < endedAt) {
    const hourStart = Math.floor(cursor / HOUR_MS) * HOUR_MS
    const sliceEnd = Math.min(endedAt, hourStart + HOUR_MS)
    slices.push({ start: cursor, ms: sliceEnd - cursor })
    cursor = sliceEnd
  }
  return slices
}

/** Split [startedAt, endedAt) into per-local-day slices (handles past-midnight). */
function splitByDay(startedAt: number, endedAt: number): Slice[] {
  const slices: Slice[] = []
  let cursor = startedAt
  while (cursor < endedAt) {
    const dayStart = startOfLocalDay(cursor)
    const sliceEnd = Math.min(endedAt, dayStart + DAY_MS)
    slices.push({ start: cursor, ms: sliceEnd - cursor })
    cursor = sliceEnd
  }
  return slices
}

export function rangeStartMs(range: AppDetailRange, now: number): number {
  switch (range) {
    case 'today':
      return startOfLocalDay(now)
    case 'week':
      return startOfLocalDay(now) - 6 * DAY_MS
    case 'month':
      return startOfLocalDay(now) - 29 * DAY_MS
    case 'year':
      return startOfLocalDay(now) - 364 * DAY_MS
    case 'all':
      return -Infinity
  }
}

/**
 * Bucket a set of intervals for the requested range.
 *
 * 'today' buckets by hour, week/month by day, year/all by month — the
 * granularity that keeps the bar count readable at each zoom level. `totalMs`
 * is always all-time regardless of range, so the modal can show "of which, this
 * week" against a stable lifetime figure.
 */
export function buildIntervalDetail(intervals: DetailInterval[], range: AppDetailRange): TimeDetail {
  const now = Date.now()
  const windowStart = rangeStartMs(range, now)

  let totalMs = 0
  for (const interval of intervals) {
    totalMs += Math.max(0, interval.endedAt - interval.startedAt)
  }

  const dayMs = new Map<number, number>()
  const hourMs = new Array(24).fill(0) as number[]
  let windowMs = 0

  for (const interval of intervals) {
    const clampedStart = Math.max(interval.startedAt, windowStart === -Infinity ? interval.startedAt : windowStart)
    if (clampedStart >= interval.endedAt) continue
    if (range === 'today') {
      for (const slice of splitByHour(clampedStart, interval.endedAt)) {
        if (slice.ms <= 0) continue
        windowMs += slice.ms
        hourMs[new Date(slice.start).getHours()] += slice.ms
      }
    } else {
      for (const slice of splitByDay(clampedStart, interval.endedAt)) {
        if (slice.ms <= 0) continue
        windowMs += slice.ms
        const dayStart = startOfLocalDay(slice.start)
        dayMs.set(dayStart, (dayMs.get(dayStart) ?? 0) + slice.ms)
      }
    }
  }

  let breakdown: AppDetailBucket[] = []
  let breakdownTitle: string
  let averageMs: number
  let averageUnit: string

  if (range === 'today') {
    breakdownTitle = 'By hour'
    breakdown = hourMs.map((ms, hour) => ({ key: String(hour), label: `${String(hour).padStart(2, '0')}h`, ms }))
    // Averaged over hours elapsed so far, not a flat 24 — at 9am a full-day
    // divisor would understate the morning by a factor of three.
    const hoursElapsed = Math.max(1, Math.ceil((now - startOfLocalDay(now)) / HOUR_MS))
    averageMs = windowMs / hoursElapsed
    averageUnit = 'hour'
  } else if (range === 'week' || range === 'month') {
    breakdownTitle = 'By day'
    const days = range === 'week' ? 7 : 30
    const firstBucketDay = startOfLocalDay(now) - (days - 1) * DAY_MS
    for (let index = 0; index < days; index++) {
      const dayStart = firstBucketDay + index * DAY_MS
      const date = new Date(dayStart)
      const label =
        range === 'week' ? WEEKDAY_LABELS[date.getDay()] : `${MONTH_LABELS[date.getMonth()]} ${date.getDate()}`
      breakdown.push({ key: String(dayStart), label, ms: dayMs.get(dayStart) ?? 0 })
    }
    averageMs = windowMs / days
    averageUnit = 'day'
  } else {
    breakdownTitle = 'By month'
    const monthly = new Map<string, { label: string; ms: number; sort: number }>()
    for (const [dayStart, ms] of dayMs.entries()) {
      const date = new Date(dayStart)
      const key = `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}`
      const label =
        range === 'year' ? MONTH_LABELS[date.getMonth()] : `${MONTH_LABELS[date.getMonth()]} ${date.getFullYear()}`
      const existing = monthly.get(key)
      if (existing) existing.ms += ms
      else monthly.set(key, { label, ms, sort: date.getFullYear() * 12 + date.getMonth() })
    }
    breakdown = Array.from(monthly.values())
      .sort((a, b) => a.sort - b.sort)
      .map((month, index) => ({ key: String(index), label: month.label, ms: month.ms }))
    // 'year' divides by a fixed 12; 'all' divides by months that actually have
    // data, so a long-dormant tracker isn't averaged down to nothing.
    averageMs = range === 'year' ? windowMs / 12 : windowMs / Math.max(1, breakdown.length)
    averageUnit = 'month'
  }

  return { totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle }
}
