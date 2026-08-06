import type { AppDetailRange, CodeStatsEntry, LanguageDetailResult } from '../shared/types'
import { buildIntervalDetail, rangeStartMs, type DetailInterval } from './intervalDetail'
import { buildImportedIntervals, buildLiveCodeIntervals, type CodeInterval } from './stats'

/**
 * How one programming language's time spread out, plus which projects it went
 * into.
 *
 * Both live sessions and imported WakaTime history count toward the timeline,
 * but only live sessions carry a real project name — imported days are
 * day-granularity totals with no attribution, so they land in a single
 * "WakaTime (imported)" bucket rather than being spread across projects they
 * may never have belonged to.
 */
export function getLanguageDetail(language: string, range: AppDetailRange): LanguageDetailResult {
  const now = Date.now()
  const windowStart = rangeStartMs(range, now)

  const live = buildLiveCodeIntervals().filter((interval) => interval.language === language)
  const imported = buildImportedIntervals().filter((interval) => interval.language === language)
  const combined = [...live, ...imported]

  const intervals: DetailInterval[] = combined.map((interval) => ({
    startedAt: interval.startedAt,
    endedAt: interval.endedAt
  }))

  const clampedMs = (interval: CodeInterval): number =>
    Math.max(0, Math.min(interval.endedAt, now) - Math.max(interval.startedAt, windowStart))

  const projectTotals = new Map<string, number>()
  for (const interval of combined) {
    const ms = clampedMs(interval)
    if (ms <= 0) continue
    const key = interval.projectName ?? 'No project'
    projectTotals.set(key, (projectTotals.get(key) ?? 0) + ms)
  }

  const byProject: CodeStatsEntry[] = Array.from(projectTotals.entries())
    .map(([key, ms]) => ({ key, label: key, ms }))
    .sort((a, b) => b.ms - a.ms)

  const importedMs = imported.reduce((sum, interval) => sum + clampedMs(interval), 0)

  return {
    language,
    range,
    byProject,
    importedMs,
    ...buildIntervalDetail(intervals, range)
  }
}
