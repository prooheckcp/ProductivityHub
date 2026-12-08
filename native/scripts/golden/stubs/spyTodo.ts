import { record } from './state'
import * as real from '../../../../src/main/store/todo'
export const listTasks = real.listTasks
export function markTaskDeadlineNotified(id: string): void {
  record({ kind: 'MarkTaskDeadlineNotified', id })
  real.markTaskDeadlineNotified(id)
}
export function resetRecurringTask(id: string): ReturnType<typeof real.resetRecurringTask> {
  record({ kind: 'ResetRecurringTask', id })
  return real.resetRecurringTask(id)
}
export function checkTimerLinkedTasks(timerId: string, ms: number): void {
  record({ kind: 'CheckTimerLinkedTasks', id: timerId, value: ms })
  real.checkTimerLinkedTasks(timerId, ms)
}
