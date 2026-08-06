import type { CodeStatsEntry, CodeStatsResult, StatsEntry, StatsQuery, StatsResult, TodoStatsResult } from '../shared/types'
import { isTrackedLanguage } from '../shared/languageExtensions'
import { currentAppUsage } from './appTracker'
import { CATEGORY_AUTO_DETECT_SUPPORTED, getAppCategory } from './appCategory'
import { currentCodingSession } from './codeTracker'
import { listAppUsageSessions } from './store/appUsage'
import { listCodingSessions } from './store/codeSessions'
import { listImportedCodingDays } from './store/importedCoding'
import { listTimers, listTimerSessions } from './store/timers'
import { listCategories, listProjects, listTasks } from './store/todo'

const RANGE_MS: Record<string, number | null> = {
  '1d': 24 * 60 * 60 * 1000,
  '7d': 7 * 24 * 60 * 60 * 1000,
  '30d': 30 * 24 * 60 * 60 * 1000,
  all: null
}

type Interval = {
  key: string
  label: string
  startedAt: number
  endedAt: number
  appName?: string
  appPath?: string | null
}

function overlapMs(interval: Interval, rangeStart: number, rangeEnd: number): number {
  const clampedStart = Math.max(interval.startedAt, rangeStart)
  const clampedEnd = Math.min(interval.endedAt, rangeEnd)
  return Math.max(0, clampedEnd - clampedStart)
}

function sumByKey(intervals: Interval[], rangeStart: number, rangeEnd: number): StatsEntry[] {
  const totals = new Map<string, { label: string; ms: number; appPath: string | null; appName?: string }>()
  for (const interval of intervals) {
    const ms = overlapMs(interval, rangeStart, rangeEnd)
    if (ms <= 0) continue
    const existing = totals.get(interval.key)
    if (existing) {
      existing.ms += ms
      if (!existing.appPath && interval.appPath) existing.appPath = interval.appPath
    } else {
      totals.set(interval.key, {
        label: interval.label,
        ms,
        appPath: interval.appPath ?? null,
        appName: interval.appName
      })
    }
  }
  return Array.from(totals.entries())
    .map(([key, v]) => ({ key, label: v.label, ms: v.ms, appPath: v.appPath }))
    .sort((a, b) => b.ms - a.ms)
}

function buildAppIntervals(): Interval[] {
  const now = Date.now()
  const intervals: Interval[] = listAppUsageSessions().map((session) => ({
    key: session.appName,
    label: session.appName,
    startedAt: session.startedAt,
    endedAt: session.endedAt,
    appName: session.appName,
    appPath: session.appPath
  }))
  const live = currentAppUsage()
  if (live) {
    intervals.push({
      key: live.appName,
      label: live.appName,
      startedAt: live.startedAt,
      endedAt: now,
      appName: live.appName,
      appPath: live.appPath
    })
  }
  return intervals
}

async function attachCategories(entries: StatsEntry[]): Promise<StatsEntry[]> {
  return Promise.all(
    entries.map(async (entry) => ({ ...entry, category: await getAppCategory(entry.label, entry.appPath ?? null) }))
  )
}

async function buildCategoryBreakdown(apps: StatsEntry[]): Promise<StatsEntry[]> {
  const totals = new Map<string, number>()
  for (const entry of apps) {
    const category = entry.category ?? 'Uncategorized'
    totals.set(category, (totals.get(category) ?? 0) + entry.ms)
  }
  return Array.from(totals.entries())
    .map(([key, ms]) => ({ key, label: key, ms }))
    .sort((a, b) => b.ms - a.ms)
}

function resolveRange(query: StatsQuery, now: number): { start: number; end: number } {
  if (query.range === 'custom') {
    return { start: query.startMs ?? 0, end: query.endMs ?? now }
  }
  const span = RANGE_MS[query.range]
  return { start: span === null ? -Infinity : now - span, end: now }
}

/**
 * Current display name for every timer id that appears in the session log.
 *
 * A TimerSession stores the name the timer had when that session ended, and
 * sumByKey labels each bucket from the first interval it meets. For a renamed
 * timer that first interval is the oldest one, so the whole bucket inherited a
 * name the timer hasn't used for months — a rename made the timer look like it
 * had vanished from longer ranges (its time was there, filed under the old
 * name) while short ranges containing only post-rename sessions looked correct.
 *
 * The live timer list is authoritative. Deleted timers have no current name, so
 * they fall back to their most recent session's snapshot.
 */
export function resolveTimerNames(): Map<string, string> {
  const names = new Map<string, string>()
  const latestSession = new Map<string, number>()
  for (const session of listTimerSessions()) {
    const seenAt = latestSession.get(session.timerId)
    if (seenAt === undefined || session.endedAt > seenAt) {
      latestSession.set(session.timerId, session.endedAt)
      names.set(session.timerId, session.timerName)
    }
  }
  // Live timers win over any historical snapshot.
  for (const timer of listTimers()) names.set(timer.id, timer.name)
  return names
}

export async function getStats(query: StatsQuery): Promise<StatsResult> {
  const now = Date.now()
  const { start, end } = resolveRange(query, now)

  const timerNames = resolveTimerNames()
  const timerIntervals: Interval[] = listTimerSessions().map((session) => ({
    key: session.timerId,
    label: timerNames.get(session.timerId) ?? session.timerName,
    startedAt: session.startedAt,
    endedAt: session.endedAt
  }))
  for (const timer of listTimers()) {
    if (timer.runningSince !== null) {
      timerIntervals.push({ key: timer.id, label: timer.name, startedAt: timer.runningSince, endedAt: now })
    }
  }

  const appIntervals = buildAppIntervals()
  const apps = await attachCategories(sumByKey(appIntervals, start, end))
  const appsAllTime = await attachCategories(sumByKey(appIntervals, -Infinity, now))
  const categories = await buildCategoryBreakdown(apps)

  const availableCategories = Array.from(
    new Set(appsAllTime.map((entry) => entry.category ?? 'Uncategorized'))
  ).sort()

  const categoryFilter = query.category ?? null
  const filteredApps = categoryFilter ? apps.filter((entry) => (entry.category ?? 'Uncategorized') === categoryFilter) : apps
  const filteredAppsAllTime = categoryFilter
    ? appsAllTime.filter((entry) => (entry.category ?? 'Uncategorized') === categoryFilter)
    : appsAllTime

  return {
    range: query.range,
    timers: sumByKey(timerIntervals, start, end),
    apps: filteredApps,
    appsAllTime: filteredAppsAllTime,
    categories,
    categorySupport: CATEGORY_AUTO_DETECT_SUPPORTED,
    availableCategories
  }
}

export function getTodoStats(query: StatsQuery): TodoStatsResult {
  const now = Date.now()
  const { start, end } = resolveRange(query, now)

  const categoryToProject = new Map(listCategories().map((c) => [c.id, c.projectId]))
  const projectNames = new Map(listProjects().map((p) => [p.id, p.name]))

  const finishedInRange = listTasks().filter(
    (task) => task.status === 'finished' && task.statusChangedAt !== null && task.statusChangedAt >= start && task.statusChangedAt <= end
  )

  const counts = new Map<string, number>()
  for (const task of finishedInRange) {
    const projectId = categoryToProject.get(task.categoryId) ?? 'unknown'
    counts.set(projectId, (counts.get(projectId) ?? 0) + 1)
  }

  const byProject = Array.from(counts.entries())
    .map(([projectId, count]) => ({ key: projectId, label: projectNames.get(projectId) ?? 'Unknown project', count }))
    .sort((a, b) => b.count - a.count)

  return { totalCompleted: finishedInRange.length, byProject }
}

type CodeInterval = { startedAt: number; endedAt: number; language: string; projectName: string | null; filePath: string; fileName: string }

/** The single project bucket all imported history lands in — the daily WakaTime
 * dump carries no project or file attribution, so inventing one per language
 * would be a lie. */
export const IMPORTED_PROJECT_LABEL = 'WakaTime (imported)'

// Imported data is stored per (day, language) with no clock times, so to reuse
// the existing overlap-based aggregation we lay each day's languages end to end
// starting at that day's local midnight. Exact placement doesn't matter — only
// that every interval stays inside its own day, which is what keeps range
// clamping ('1d' / '7d' / custom) honest at the boundaries.
function buildImportedIntervals(): CodeInterval[] {
  const byDate = new Map<string, { language: string; ms: number }[]>()
  for (const day of listImportedCodingDays()) {
    if (!isTrackedLanguage(day.language) || day.ms <= 0) continue
    const bucket = byDate.get(day.date)
    if (bucket) bucket.push(day)
    else byDate.set(day.date, [day])
  }

  const intervals: CodeInterval[] = []
  for (const [date, languages] of byDate.entries()) {
    const [year, month, dayOfMonth] = date.split('-').map(Number)
    if (!year || !month || !dayOfMonth) continue
    const midnight = new Date(year, month - 1, dayOfMonth).getTime()
    // A day can't hold more than 24h; scale down rather than spill into the next
    // day, which would corrupt that day's totals.
    const total = languages.reduce((sum, entry) => sum + entry.ms, 0)
    const dayMs = 24 * 60 * 60 * 1000
    const scale = total > dayMs ? dayMs / total : 1

    let cursor = midnight
    for (const entry of languages) {
      const ms = Math.floor(entry.ms * scale)
      if (ms <= 0) continue
      intervals.push({
        startedAt: cursor,
        endedAt: cursor + ms,
        language: entry.language,
        projectName: IMPORTED_PROJECT_LABEL,
        filePath: `wakatime:${date}:${entry.language}`,
        fileName: entry.language
      })
      cursor += ms
    }
  }
  return intervals
}

function sumCodeByKey(
  intervals: CodeInterval[],
  rangeStart: number,
  rangeEnd: number,
  keyOf: (i: CodeInterval) => string,
  labelOf: (i: CodeInterval) => string
): CodeStatsEntry[] {
  const totals = new Map<string, { label: string; ms: number }>()
  for (const interval of intervals) {
    const clampedStart = Math.max(interval.startedAt, rangeStart)
    const clampedEnd = Math.min(interval.endedAt, rangeEnd)
    const ms = Math.max(0, clampedEnd - clampedStart)
    if (ms <= 0) continue
    const key = keyOf(interval)
    const existing = totals.get(key)
    if (existing) existing.ms += ms
    else totals.set(key, { label: labelOf(interval), ms })
  }
  return Array.from(totals.entries())
    .map(([key, v]) => ({ key, label: v.label, ms: v.ms }))
    .sort((a, b) => b.ms - a.ms)
}

function sumCodeByProjectAndFile(
  intervals: CodeInterval[],
  rangeStart: number,
  rangeEnd: number
): Record<string, CodeStatsEntry[]> {
  const byProject = new Map<string, Map<string, { label: string; ms: number; language: string }>>()
  for (const interval of intervals) {
    const clampedStart = Math.max(interval.startedAt, rangeStart)
    const clampedEnd = Math.min(interval.endedAt, rangeEnd)
    const ms = Math.max(0, clampedEnd - clampedStart)
    if (ms <= 0) continue
    const projectKey = interval.projectName ?? 'No project'
    let files = byProject.get(projectKey)
    if (!files) {
      files = new Map()
      byProject.set(projectKey, files)
    }
    const existing = files.get(interval.filePath)
    if (existing) existing.ms += ms
    else files.set(interval.filePath, { label: interval.fileName, ms, language: interval.language })
  }

  const result: Record<string, CodeStatsEntry[]> = {}
  for (const [projectKey, files] of byProject.entries()) {
    result[projectKey] = Array.from(files.entries())
      .map(([key, v]) => ({ key, label: v.label, ms: v.ms, language: v.language }))
      .sort((a, b) => b.ms - a.ms)
  }
  return result
}

/** Live coding intervals (recorded sessions plus whatever is being edited right
 *  now). Only languages in the extension map are counted — unknown extensions
 *  that fell back to a raw languageId or 'Other' are excluded from code stats. */
export function buildLiveCodeIntervals(): CodeInterval[] {
  const now = Date.now()
  const intervals: CodeInterval[] = listCodingSessions()
    .filter((session) => isTrackedLanguage(session.language))
    .map((session) => ({
      startedAt: session.startedAt,
      endedAt: session.endedAt,
      language: session.language,
      projectName: session.projectName,
      filePath: session.filePath,
      fileName: session.fileName
    }))
  const live = currentCodingSession()
  if (live && isTrackedLanguage(live.language)) {
    intervals.push({
      startedAt: live.startedAt,
      endedAt: now,
      language: live.language,
      projectName: live.projectName,
      filePath: live.filePath,
      fileName: live.fileName
    })
  }
  return intervals
}

export { buildImportedIntervals }
export type { CodeInterval }

export function getCodeStats(query: StatsQuery): CodeStatsResult {
  const now = Date.now()
  const { start, end } = resolveRange(query, now)

  const intervals = buildLiveCodeIntervals()
  const imported = buildImportedIntervals()
  const combined = [...intervals, ...imported]

  const byLanguage = sumCodeByKey(combined, start, end, (i) => i.language, (i) => i.language)
  const byProject = sumCodeByKey(combined, start, end, (i) => i.projectName ?? 'No project', (i) => i.projectName ?? 'No project')
  // File breakdown stays live-only — imported days have no file attribution, and
  // a modal listing one synthetic "file" per language would be noise.
  const byProjectFile = sumCodeByProjectAndFile(intervals, start, end)
  const totalMs = byLanguage.reduce((sum, entry) => sum + entry.ms, 0)
  const importedMs = imported.reduce(
    (sum, i) => sum + Math.max(0, Math.min(i.endedAt, end) - Math.max(i.startedAt, start)),
    0
  )

  return { totalMs, byLanguage, byProject, byProjectFile, importedMs }
}
