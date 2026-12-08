import type { CodingSession } from '../../../../src/shared/types'
import { G } from './state'
import * as real from '../../../../src/main/store/codeSessions'
export const listCodingSessions = real.listCodingSessions
export function appendCodingSession(session: CodingSession): void {
  G.log.push({ kind: 'session', session })
  real.appendCodingSession(session)
}
