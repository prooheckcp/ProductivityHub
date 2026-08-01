import type { AppCategory } from '@shared/appLeaderboardCatalog'
import { supabase } from '../supabase/client'
import { isMissingSchema } from './leaderboardApi'

/** Catalog item name -> PNG data URL. */
export type SharedIcons = Record<string, string>

// Icons never change once contributed (first write wins server-side), so they
// can be held for a good while. Kept per category.
const TTL_MS = 10 * 60 * 1000
const cache = new Map<AppCategory, { icons: SharedIcons; at: number }>()
const inFlight = new Map<AppCategory, Promise<SharedIcons>>()

/**
 * Icons other users have contributed for this category — the ones covering apps
 * that aren't installed on this machine. Returns {} if the table isn't there yet
 * (schema not applied) or the request fails; icons are a nicety, never an error.
 */
export async function fetchSharedAppIcons(category: AppCategory): Promise<SharedIcons> {
  const hit = cache.get(category)
  if (hit && Date.now() - hit.at < TTL_MS) return hit.icons
  const pending = inFlight.get(category)
  if (pending) return pending

  const request = (async () => {
    const icons: SharedIcons = {}
    try {
      const { data, error } = await supabase.from('app_icons').select('item, data_url').eq('category', category)
      if (error) {
        if (!isMissingSchema(error)) throw error
      } else {
        for (const row of data ?? []) {
          const item = row.item as string
          const url = row.data_url as string
          if (item && url) icons[item] = url
        }
      }
    } catch {
      // Offline / transient — fall back to local icons only, and retry next mount.
      return icons
    }
    cache.set(category, { icons, at: Date.now() })
    return icons
  })().finally(() => {
    inFlight.delete(category)
  })

  inFlight.set(category, request)
  return request
}

// Last attempt per item, so a contribution isn't retried in a loop. A rejection
// is usually temporary — most often the user's app_leaderboard row for that item
// hasn't been pushed by the sync engine yet — so failures are retried after a
// cooldown rather than written off for the whole session. Accepted ones are never
// retried (RETRY_NEVER), since the server won't take a second icon anyway.
const RETRY_NEVER = Number.POSITIVE_INFINITY
const RETRY_COOLDOWN_MS = 5 * 60 * 1000
const attempted = new Map<string, number>()

function mayAttempt(key: string): boolean {
  const last = attempted.get(key)
  if (last === undefined) return true
  return last !== RETRY_NEVER && Date.now() - last > RETRY_COOLDOWN_MS
}

/**
 * Offer this machine's icons for apps the server has none for, so users without
 * those apps installed still see one. Fire-and-forget: the RPC validates that
 * the caller actually tracks the app and refuses to overwrite an existing icon,
 * so the worst case here is a no-op.
 */
export async function contributeAppIcons(
  category: AppCategory,
  local: SharedIcons,
  shared: SharedIcons
): Promise<void> {
  const platform = window.electron?.process?.platform ?? null
  for (const [item, dataUrl] of Object.entries(local)) {
    if (shared[item]) continue
    const key = `${category}/${item}`
    if (!mayAttempt(key)) continue
    attempted.set(key, Date.now())
    try {
      const { data, error } = await supabase.rpc('contribute_app_icon', {
        p_category: category,
        p_item: item,
        p_data_url: dataUrl,
        p_platform: platform
      })
      if (!error && data === true) {
        attempted.set(key, RETRY_NEVER)
        // The icon is on the server now, so the cached set for this category is
        // stale — let the next read pick it up.
        cache.delete(category)
      }
    } catch {
      // Never surface this — contributing is a background courtesy.
    }
  }
}
