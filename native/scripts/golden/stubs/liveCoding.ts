import { G } from './state'
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export function currentCodingSession(): any {
  return G.liveCoding ? { ...G.liveCoding } : null
}
