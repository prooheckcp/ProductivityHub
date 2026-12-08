import { record } from './state'
import * as real from '../../../../src/main/store/clock'
export const findDueAlarms = real.findDueAlarms
export function markAlarmTriggered(id: string): void {
  record({ kind: 'MarkAlarmTriggered', id })
  real.markAlarmTriggered(id)
}
export function finalizeExpiredCountdownTimers(now: number): ReturnType<typeof real.finalizeExpiredCountdownTimers> {
  const done = real.finalizeExpiredCountdownTimers(now)
  for (const t of done) record({ kind: 'FinishCountdownTimer', id: t.id })
  return done
}
