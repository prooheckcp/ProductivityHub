import { useEffect, useState } from 'react'
import { categoryForItem, type LeaderboardCategory } from '@shared/appLeaderboardCatalog'
import { getCachedIcon, resolveAppIcon } from '../features/stats/appIconCache'
import { contributeAppIcons, fetchSharedAppIcons, type SharedIcons } from './appIconShare'
import { loadAppItemUsage } from './leaderboardUsage'

/** Icons for the apps in this category that are installed on this machine. */
async function resolveLocalIcons(category: Exclude<LeaderboardCategory, 'code'>): Promise<SharedIcons> {
  const usage = await loadAppItemUsage()
  const icons: SharedIcons = {}
  await Promise.all(
    Array.from(usage, async ([item, { appPath }]) => {
      // The usage map spans both app categories (it's keyed by item name alone),
      // so filter down to the board being shown.
      if (!appPath || categoryForItem(item) !== category) return
      // getCachedIcon first so anything the Stats page already resolved costs
      // nothing; resolveAppIcon shares that same cache for the rest.
      const cached = getCachedIcon(appPath)
      const url = cached !== undefined ? cached : await resolveAppIcon(appPath)
      if (url) icons[item] = url
    })
  )
  return icons
}

/**
 * Icons for the Developer Tools / Games leaderboard items, keyed by catalog item
 * name.
 *
 * Two sources, because no single machine has every app installed:
 *  - locally installed apps reuse the very icon cache the Stats page fills, so an
 *    app whose icon is already cached shows up with no extra work;
 *  - everything else comes from icons other users contributed for those apps.
 *
 * The local icon wins where both exist — it's the real icon from this machine,
 * for this platform. Anything local the server lacks gets contributed back.
 *
 * Returns {} for the code category, which has its own bundled language icons.
 */
export function useLeaderboardAppIcons(
  category: LeaderboardCategory,
  enabled: boolean
): Record<string, string> {
  const [icons, setIcons] = useState<Record<string, string>>({})

  useEffect(() => {
    // Always clear first so one board never shows the previous board's icons.
    setIcons({})
    if (category === 'code' || !enabled) return
    let cancelled = false
    // Render whichever source lands first rather than waiting on both — the
    // local pass is usually instant off the cache, the network one isn't.
    const localPromise = resolveLocalIcons(category)
    const sharedPromise = fetchSharedAppIcons(category)
    localPromise.then((local) => !cancelled && setIcons((prev) => ({ ...prev, ...local })))
    sharedPromise.then((shared) => {
      // Shared icons go underneath anything local already put there.
      if (!cancelled) setIcons((prev) => ({ ...shared, ...prev }))
    })

    Promise.all([localPromise, sharedPromise]).then(([local, shared]) => {
      if (!cancelled) void contributeAppIcons(category, local, shared)
    })

    return () => {
      cancelled = true
    }
  }, [category, enabled])

  return icons
}
