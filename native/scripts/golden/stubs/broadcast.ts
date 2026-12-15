import { record } from './state'
export function setBroadcastTarget(): void {}
export function broadcast(channel: string, ...args: unknown[]): void {
  const payload = args[0] as Record<string, unknown> | undefined
  if (channel === 'todo:recurring-due') {
    record({ kind: 'BroadcastRecurringDue', id: payload?.id, title: payload?.name })
  } else if (channel === 'calendar:reminder') {
    record({ kind: 'BroadcastCalendarReminder', id: payload?.eventId, reminder: payload })
  }
}
