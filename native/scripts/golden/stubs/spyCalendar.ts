import { record } from './state'
import * as real from '../../../../src/main/store/calendar'
export const listCalendars = real.listCalendars
export const listEvents = real.listEvents
export const reminderKey = real.reminderKey
export function markReminderFired(id: string, occurrenceStartMs: number, minutes: number): void {
  record({ kind: 'MarkReminderFired', id, value: occurrenceStartMs, minutes })
  real.markReminderFired(id, occurrenceStartMs, minutes)
}
