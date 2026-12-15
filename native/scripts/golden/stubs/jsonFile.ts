// In-memory replacement for store/jsonFile.ts: every store reads and writes
// JSON text in G.files, keyed by file name.
import { G } from './state'
export function readJsonFile<T>(path: string, fallback: T): T {
  const raw = G.files[path]
  if (raw === undefined || !raw.trim()) return fallback
  return JSON.parse(raw) as T
}
export function writeJsonFile<T>(path: string, data: T): void {
  G.files[path] = JSON.stringify(data)
}
