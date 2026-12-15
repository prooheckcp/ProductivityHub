import type { AppUsageSession } from '../../../../src/shared/types'
import { G } from './state'
import * as real from '../../../../src/main/store/appUsage'
export function appendAppUsageSession(session: AppUsageSession): void {
  G.log.push({ kind: 'session', session })
  real.appendAppUsageSession(session)
}
