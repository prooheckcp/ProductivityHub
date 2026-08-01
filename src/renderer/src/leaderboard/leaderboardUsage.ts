import { useEffect, useState } from 'react'
import { matchAppToItem, type LeaderboardCategory } from '@shared/appLeaderboardCatalog'

/** What the user has locally tracked for one catalog item. */
export type AppItemUsage = { appPath: string | null; ms: number }

// Building these maps means aggregating all-time usage in main, so the results
// are memoised for a short while — switching category tabs or leaving and
// re-entering the page shouldn't re-run them.
const TTL_MS = 60 * 1000

let appsCache: { map: Map<string, AppItemUsage>; at: number } | null = null
let appsInFlight: Promise<Map<string, AppItemUsage>> | null = null
let codeCache: { map: Map<string, number>; at: number } | null = null
let codeInFlight: Promise<Map<string, number>> | null = null

/** Catalog item name -> the local app path + all-time tracked time. */
export async function loadAppItemUsage(): Promise<Map<string, AppItemUsage>> {
  if (appsCache && Date.now() - appsCache.at < TTL_MS) return appsCache.map
  if (appsInFlight) return appsInFlight
  appsInFlight = (async () => {
    const map = new Map<string, AppItemUsage>()
    try {
      const stats = await window.api.stats.get({ range: 'all' })
      // appsAllTime is sorted by time desc, so the first path that maps to an
      // item is the one the user actually spent their time in — that's the one
      // whose icon we want if two tracked apps collapse onto one catalog item
      // (e.g. "Code" and "Code - Insiders" both → VS Code). Their times add up.
      for (const entry of stats.appsAllTime) {
        const match = matchAppToItem(entry.label)
        if (!match) continue
        const existing = map.get(match.item)
        if (!existing) {
          map.set(match.item, { appPath: entry.appPath ?? null, ms: entry.ms })
          continue
        }
        existing.ms += entry.ms
        if (!existing.appPath) existing.appPath = entry.appPath ?? null
      }
    } catch {
      // Stats unavailable (e.g. overlay window) — fall back to no usage.
    }
    appsCache = { map, at: Date.now() }
    return map
  })().finally(() => {
    appsInFlight = null
  })
  return appsInFlight
}

/** Lowercased language name -> all-time coding time (live + imported). */
async function loadCodeItemUsage(): Promise<Map<string, number>> {
  if (codeCache && Date.now() - codeCache.at < TTL_MS) return codeCache.map
  if (codeInFlight) return codeInFlight
  codeInFlight = (async () => {
    const map = new Map<string, number>()
    try {
      const stats = await window.api.stats.getCode({ range: 'all' })
      for (const entry of stats.byLanguage) map.set(entry.label.toLowerCase(), entry.ms)
    } catch {
      // Stats unavailable — fall back to no usage.
    }
    codeCache = { map, at: Date.now() }
    return map
  })().finally(() => {
    codeInFlight = null
  })
  return codeInFlight
}

export type LeaderboardItemUsage = {
  /** Lowercased item name -> the user's own all-time ms for it. */
  ms: Record<string, number>
  /** False until the local lookup settles, so callers can wait before ordering. */
  ready: boolean
}

/**
 * How much time the signed-in user has personally tracked on each leaderboard
 * item, so the filter can lead with the boards they actually care about. Read
 * from local stats — the same numbers the Stats page shows.
 */
export function useLeaderboardItemUsage(category: LeaderboardCategory): LeaderboardItemUsage {
  const [usage, setUsage] = useState<LeaderboardItemUsage>({ ms: {}, ready: false })

  useEffect(() => {
    let cancelled = false
    setUsage({ ms: {}, ready: false })
    const load =
      category === 'code'
        ? loadCodeItemUsage()
        : loadAppItemUsage().then(
            (map) => new Map(Array.from(map, ([item, u]) => [item.toLowerCase(), u.ms] as const))
          )
    load.then((map) => {
      if (!cancelled) setUsage({ ms: Object.fromEntries(map), ready: true })
    })
    return () => {
      cancelled = true
    }
  }, [category])

  return usage
}
