import type { DataBundle } from '@shared/types'
import { computeTotalTrackedMs, pickSyncedSettings } from '@shared/syncBundle'
import { isTrackedLanguage } from '@shared/languageExtensions'
import { matchAppToItem } from '@shared/appLeaderboardCatalog'
import { supabase } from '../supabase/client'

export type RemoteData = {
  bundle: Partial<DataBundle>
  totalTrackedMs: number
  updatedAt: string
} | null

// True when a bundle actually contains user content worth uploading (used to
// decide whether to offer the "upload local data?" prompt on first login).
export function bundleHasData(bundle: Partial<DataBundle>): boolean {
  return Boolean(
    bundle.timers?.length ||
      bundle.timerSessions?.length ||
      bundle.tasks?.length ||
      bundle.projects?.length ||
      bundle.notes?.length ||
      bundle.appUsageSessions?.length ||
      bundle.codingSessions?.length ||
      bundle.alarms?.length ||
      bundle.countdownTimers?.length
  )
}

export async function pullRemote(userId: string): Promise<RemoteData> {
  const { data, error } = await supabase
    .from('user_data')
    .select('bundle, total_tracked_ms, updated_at')
    .eq('user_id', userId)
    .maybeSingle()
  if (error) throw error
  if (!data) return null
  return {
    bundle: (data.bundle ?? {}) as Partial<DataBundle>,
    totalTrackedMs: Number(data.total_tracked_ms ?? 0),
    updatedAt: data.updated_at as string
  }
}

export async function pushRemote(userId: string, bundle: DataBundle): Promise<{ error: string | null }> {
  // Machine-only settings (launchAtLogin, showTimerOverlay) never leave this
  // device — replace settings with just the synced theme fields before upload.
  const cloudBundle = { ...bundle, settings: pickSyncedSettings(bundle.settings) }
  const totalTrackedMs = computeTotalTrackedMs(bundle)
  const { error } = await supabase
    .from('user_data')
    .upsert({ user_id: userId, bundle: cloudBundle, total_tracked_ms: totalTrackedMs }, { onConflict: 'user_id' })
  if (!error) writeLastBackupAt(userId, Date.now())
  return { error: error ? error.message : null }
}

// ---- Upload pacing ----
// `user_data.bundle` is a full snapshot of every session ever tracked (tens of
// MB for a long-time user), and Postgres rewrites the whole JSONB value on each
// update. Uploading it every few seconds exhausted the project's Disk IO budget,
// which throttled the database until Auth stopped answering (HTTP 522). The
// snapshot only exists to seed a fresh machine — local data is authoritative —
// so it is backed up rarely. The leaderboards are tiny and user-visible, so they
// go more often, and only the rows whose values actually changed are sent.
const TICK_MS = 60 * 1000
const LEADERBOARD_INTERVAL_MS = 5 * 60 * 1000
const BACKUP_INTERVAL_MS = 6 * 60 * 60 * 1000

// Persisted so restarting the app doesn't re-upload the snapshot every launch.
function lastBackupKey(userId: string): string {
  return `sync:last-backup-at:${userId}`
}

function readLastBackupAt(userId: string): number {
  try {
    return Number(localStorage.getItem(lastBackupKey(userId))) || 0
  } catch {
    return 0
  }
}

function writeLastBackupAt(userId: string, at: number): void {
  try {
    localStorage.setItem(lastBackupKey(userId), String(at))
  } catch {
    // Storage unavailable — worst case the next launch backs up once more.
  }
}

// Leaderboard rows whose content differs from what this session last sent
// successfully. `sent` maps a row's conflict key to its serialized content; with
// no cache every row counts as changed.
function changedRows<T>(rows: T[], keyOf: (row: T) => string, sent: Map<string, string> | undefined): T[] {
  return sent ? rows.filter((row) => sent.get(keyOf(row)) !== JSON.stringify(row)) : rows
}

function markRowsSent<T>(rows: T[], keyOf: (row: T) => string, sent: Map<string, string> | undefined): void {
  if (sent) for (const row of rows) sent.set(keyOf(row), JSON.stringify(row))
}

// ---- Leaderboard aggregation (per language: all-time / today / this week) ----
// Dates are computed in UTC so they line up exactly with the Postgres RPCs,
// which use `(now() at time zone 'utc')` and `to_char(..., 'IYYY"-W"IW')`.

function utcDateString(date: Date): string {
  return date.toISOString().slice(0, 10) // YYYY-MM-DD (UTC)
}

// ISO week key like "2026-W29", matching Postgres to_char(ts, 'IYYY"-W"IW').
export function isoWeekKey(date: Date): string {
  const d = new Date(Date.UTC(date.getUTCFullYear(), date.getUTCMonth(), date.getUTCDate()))
  const dayNum = (d.getUTCDay() + 6) % 7 // Mon=0 … Sun=6
  d.setUTCDate(d.getUTCDate() - dayNum + 3) // move to Thursday of this ISO week
  const isoYear = d.getUTCFullYear()
  const firstThursday = new Date(Date.UTC(isoYear, 0, 4))
  const firstDayNum = (firstThursday.getUTCDay() + 6) % 7
  firstThursday.setUTCDate(firstThursday.getUTCDate() - firstDayNum + 3)
  const week = 1 + Math.round((d.getTime() - firstThursday.getTime()) / (7 * 24 * 3600 * 1000))
  return `${isoYear}-W${String(week).padStart(2, '0')}`
}

// Recompute the caller's per-language totals from coding sessions and upsert them
// to the public leaderboard. All languages are always written (today/week reset
// to 0 when a session isn't in the current window) so stale windows clear out.
export async function pushLeaderboard(
  userId: string,
  bundle: DataBundle,
  sent?: Map<string, string>
): Promise<{ error: string | null }> {
  const now = new Date()
  const todayStr = utcDateString(now)
  const weekKey = isoWeekKey(now)
  const map = new Map<string, { all: number; today: number; week: number }>()

  for (const s of bundle.codingSessions) {
    const language = (s.language || '').trim()
    // Only rank languages we actually track (skip 'Other', raw languageIds, etc.)
    if (!language || !isTrackedLanguage(language)) continue
    const cur = map.get(language) ?? { all: 0, today: 0, week: 0 }
    cur.all += s.durationMs
    const started = new Date(s.startedAt)
    if (utcDateString(started) === todayStr) cur.today += s.durationMs
    if (isoWeekKey(started) === weekKey) cur.week += s.durationMs
    map.set(language, cur)
  }
  if (map.size === 0) return { error: null }

  const rows = [...map].map(([language, v]) => ({
    user_id: userId,
    language,
    all_time_ms: v.all,
    today_ms: v.today,
    today_date: todayStr,
    week_ms: v.week,
    week_key: weekKey
  }))
  const keyOf = (row: (typeof rows)[number]): string => row.language
  const changed = changedRows(rows, keyOf, sent)
  if (changed.length === 0) return { error: null }
  const { error } = await supabase.from('coding_leaderboard').upsert(changed, { onConflict: 'user_id,language' })
  if (error) {
    // eslint-disable-next-line no-console
    console.warn('[sync] leaderboard push failed (will retry):', error.message)
    return { error: error.message }
  }
  markRowsSent(changed, keyOf, sent)
  return { error: null }
}

// Aggregate app-usage sessions into (category, item) buckets and upsert them to
// the app leaderboard. Only apps in the curated catalog (Dev Tools / Games) are
// ranked; everything else is ignored.
export async function pushAppLeaderboard(
  userId: string,
  bundle: DataBundle,
  sent?: Map<string, string>
): Promise<{ error: string | null }> {
  const now = new Date()
  const todayStr = utcDateString(now)
  const weekKey = isoWeekKey(now)
  const map = new Map<string, { category: string; item: string; all: number; today: number; week: number }>()

  for (const s of bundle.appUsageSessions) {
    const match = matchAppToItem(s.appName)
    if (!match) continue
    const key = `${match.category}|${match.item}`
    const cur = map.get(key) ?? { category: match.category, item: match.item, all: 0, today: 0, week: 0 }
    cur.all += s.durationMs
    const started = new Date(s.startedAt)
    if (utcDateString(started) === todayStr) cur.today += s.durationMs
    if (isoWeekKey(started) === weekKey) cur.week += s.durationMs
    map.set(key, cur)
  }
  if (map.size === 0) return { error: null }

  const rows = [...map.values()].map((v) => ({
    user_id: userId,
    category: v.category,
    item: v.item,
    all_time_ms: v.all,
    today_ms: v.today,
    today_date: todayStr,
    week_ms: v.week,
    week_key: weekKey
  }))
  const keyOf = (row: (typeof rows)[number]): string => `${row.category}|${row.item}`
  const changed = changedRows(rows, keyOf, sent)
  if (changed.length === 0) return { error: null }
  const { error } = await supabase.from('app_leaderboard').upsert(changed, { onConflict: 'user_id,category,item' })
  if (error) {
    // eslint-disable-next-line no-console
    console.warn('[sync] app leaderboard push failed (will retry):', error.message)
    return { error: error.message }
  }
  markRowsSent(changed, keyOf, sent)
  return { error: null }
}

// A small, cheap content signature so the snapshot is only re-uploaded when
// something changed. (Leaderboard day/week rollovers don't need it: their rows
// carry today_date/week_key, so a rollover changes the rows themselves.)
function signature(bundle: DataBundle): string {
  return JSON.stringify({
    t: computeTotalTrackedMs(bundle),
    counts: [
      bundle.timers.length,
      bundle.timerSessions.length,
      bundle.tasks.length,
      bundle.projects.length,
      bundle.categories.length,
      bundle.notes.length,
      bundle.noteGroups.length,
      bundle.noteFiles.length,
      bundle.alarms.length,
      bundle.countdownTimers.length,
      bundle.appUsageSessions.length,
      bundle.codingSessions.length
    ],
    settings: pickSyncedSettings(bundle.settings),
    achievements: Object.keys(bundle.achievements?.unlocked ?? {}).length
  })
}

// Periodically pushes local changes to the cloud while signed in: changed
// leaderboard rows every LEADERBOARD_INTERVAL_MS, the full snapshot at most every
// BACKUP_INTERVAL_MS. Hiding the window or quitting flushes the leaderboards
// early (cheap), never the snapshot. Returns a stop() cleanup.
export function startPushEngine(userId: string): () => void {
  let stopped = false
  let busy = false
  let lastLeaderboardAt = 0
  // Signature of the bundle as of the last snapshot this session uploaded, so an
  // idle machine doesn't re-upload an identical snapshot every interval.
  let lastBackupSignature = ''
  const codingRowsSent = new Map<string, string>()
  const appRowsSent = new Map<string, string>()

  async function flush(forceLeaderboards: boolean): Promise<void> {
    // A snapshot upload can outlast a tick; never run two flushes at once.
    if (stopped || busy) return
    const now = Date.now()
    const leaderboardsDue = forceLeaderboards || now - lastLeaderboardAt >= LEADERBOARD_INTERVAL_MS
    const backupDue = now - readLastBackupAt(userId) >= BACKUP_INTERVAL_MS
    if (!leaderboardsDue && !backupDue) return
    busy = true
    try {
      // Never push one identity's data dir under another identity's user id.
      // Sign-out switches the active dir to guest BEFORE reloading the window,
      // and that reload fires our own `beforeunload` handler — which used to
      // upload the guest bundle over the departing account's user_data and
      // leaderboard rows. Re-check the main process's live identity here rather
      // than relying on teardown ordering, so the visibilitychange and interval
      // paths are covered too.
      const identity = await window.api.auth.getState()
      if (identity.mode !== 'account' || identity.userId !== userId) return

      const bundle = await window.api.data.getBundle()
      // Push each independently — a user_data failure (e.g. anti-cheat) must not
      // block the leaderboards, and vice-versa. Failures retry on a later tick.
      if (leaderboardsDue) {
        const leaderboard = await pushLeaderboard(userId, bundle, codingRowsSent)
        const appLeaderboard = await pushAppLeaderboard(userId, bundle, appRowsSent)
        if (!leaderboard.error && !appLeaderboard.error) lastLeaderboardAt = now
      }
      if (backupDue) {
        const sig = signature(bundle)
        if (sig !== lastBackupSignature) {
          const userData = await pushRemote(userId, bundle)
          if (userData.error) {
            // eslint-disable-next-line no-console
            console.warn('[sync] user_data push failed (will retry):', userData.error)
          } else {
            lastBackupSignature = sig
          }
        }
      }
    } catch (err) {
      // eslint-disable-next-line no-console
      console.warn('[sync] push error (will retry):', err)
    } finally {
      busy = false
    }
  }

  const interval = setInterval(() => void flush(false), TICK_MS)
  const onHide = (): void => {
    if (document.visibilityState === 'hidden') void flush(true)
  }
  const onUnload = (): void => {
    void flush(true)
  }
  document.addEventListener('visibilitychange', onHide)
  window.addEventListener('beforeunload', onUnload)

  // Flush once on start so the leaderboards are current immediately on login.
  // The snapshot only goes up if the last backup is older than the interval.
  void flush(true)

  return () => {
    stopped = true
    clearInterval(interval)
    document.removeEventListener('visibilitychange', onHide)
    window.removeEventListener('beforeunload', onUnload)
  }
}
