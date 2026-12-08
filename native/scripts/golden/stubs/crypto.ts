import { G } from './state'
export function randomUUID(): string {
  G.uuid += 1
  return `uuid-${String(G.uuid).padStart(4, '0')}`
}
