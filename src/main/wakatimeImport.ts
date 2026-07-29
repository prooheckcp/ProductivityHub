import { safeStorage } from 'electron'
import { existsSync, readFileSync, rmSync, writeFileSync } from 'fs'
import type { ImportedCodingDay, WakaTimeImportState, WakaTimeImportSummary } from '../shared/types'
import { dataFile } from './store/paths'
import {
  getWakaTimeImportState,
  listImportedCodingDays,
  replaceImportedCodingDays,
  setWakaTimeImportState
} from './store/importedCoding'
import { listAppUsageSessions } from './store/appUsage'
import { listCodingSessions } from './store/codeSessions'
import { listTimerSessions } from './store/timers'

const keyFile = (): string => dataFile('wakatime-key.bin')

/** Local 'YYYY-MM-DD' for a timestamp (not UTC — the cutoff is about the user's
 * own days, and toISOString would shift it for anyone west of GMT). */
function localDateString(ms: number): string {
  const date = new Date(ms)
  const month = String(date.getMonth() + 1).padStart(2, '0')
  const day = String(date.getDate()).padStart(2, '0')
  return `${date.getFullYear()}-${month}-${day}`
}

/** The earliest moment this app recorded anything for the current identity —
 * i.e. "when you started using Shiba Track". Sent to the edge function as the
 * client's proposed cutoff; the server clamps it with `min(..., account created)`
 * so a tampered value can only ever import less. */
export function firstTrackedDate(): string {
  let earliest = Infinity
  for (const session of listCodingSessions()) earliest = Math.min(earliest, session.startedAt)
  for (const session of listAppUsageSessions()) earliest = Math.min(earliest, session.startedAt)
  for (const session of listTimerSessions()) earliest = Math.min(earliest, session.startedAt)
  return localDateString(Number.isFinite(earliest) ? earliest : Date.now())
}

/** Persist a completed import. Replaces rather than appends, so a retry after a
 * partial failure can never double-count. */
export function saveImportedDays(days: ImportedCodingDay[], summary: WakaTimeImportSummary): void {
  replaceImportedCodingDays(days)
  setWakaTimeImportState({ status: 'done', summary })
  clearStoredKey()
}

export function clearImportedDays(): void {
  replaceImportedCodingDays([])
  setWakaTimeImportState({ status: 'idle' })
  clearStoredKey()
}

export function importedCodingTotalMs(): number {
  return listImportedCodingDays().reduce((sum, day) => sum + day.ms, 0)
}

// ---- API key handling -------------------------------------------------------
// A WakaTime data dump takes minutes to build, so the import has to survive the
// app being closed — which means the key has to outlive the renderer that
// collected it. It's held in OS-encrypted storage (Keychain / DPAPI) for exactly
// as long as an import is pending, and wiped the moment it finishes or fails.

export function storeKeyForPendingImport(apiKey: string): void {
  if (!safeStorage.isEncryptionAvailable()) return
  writeFileSync(keyFile(), safeStorage.encryptString(apiKey))
}

export function readStoredKey(): string | null {
  try {
    if (!existsSync(keyFile()) || !safeStorage.isEncryptionAvailable()) return null
    return safeStorage.decryptString(readFileSync(keyFile()))
  } catch {
    return null
  }
}

export function clearStoredKey(): void {
  try {
    rmSync(keyFile(), { force: true })
  } catch {
    /* nothing to clean up */
  }
}

export function markImportPending(dumpId: string | null, percent: number): void {
  const existing = getWakaTimeImportState()
  const startedAt = existing.status === 'pending' ? existing.startedAt : Date.now()
  setWakaTimeImportState({ status: 'pending', dumpId, startedAt, percent })
}

export function markImportFailed(message: string): void {
  setWakaTimeImportState({ status: 'error', message })
  clearStoredKey()
}

/** State plus the stored key, so a relaunch can resume polling a dump that was
 * still building when the app closed. */
export function resumableImport(): { state: WakaTimeImportState; apiKey: string | null } {
  const state = getWakaTimeImportState()
  return { state, apiKey: state.status === 'pending' ? readStoredKey() : null }
}
