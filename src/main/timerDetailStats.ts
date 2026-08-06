import type { AppDetailRange, TimerDetailResult } from '../shared/types'
import { buildIntervalDetail, type DetailInterval } from './intervalDetail'
import { resolveTimerNames } from './stats'
import { listTimers, listTimerSessions } from './store/timers'

/**
 * How one timer's tracked time spread out over the selected range.
 *
 * Keyed by timer id rather than name so a renamed timer keeps one continuous
 * history — the same reason getStats resolves names through resolveTimerNames.
 */
export function getTimerDetail(timerId: string, range: AppDetailRange): TimerDetailResult {
  const now = Date.now()
  const timer = listTimers().find((entry) => entry.id === timerId) ?? null

  const intervals: DetailInterval[] = listTimerSessions()
    .filter((session) => session.timerId === timerId)
    .map((session) => ({ startedAt: session.startedAt, endedAt: session.endedAt }))

  // A running timer's current stretch isn't a session yet, but it is time the
  // user can see ticking — leaving it out would make the modal disagree with
  // the timer card next to it.
  if (timer?.runningSince != null) {
    intervals.push({ startedAt: timer.runningSince, endedAt: now })
  }

  return {
    timerId,
    name: timer?.name ?? resolveTimerNames().get(timerId) ?? 'Deleted timer',
    range,
    deleted: timer === null,
    ...buildIntervalDetail(intervals, range)
  }
}
