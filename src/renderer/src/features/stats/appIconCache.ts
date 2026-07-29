// Resolved icons are cached forever; failures (null) are cached only briefly so
// a missing icon is retried later — e.g. once the app has run again / its icon
// becomes extractable — instead of staying blank for the whole session.
type CacheEntry = { url: string | null; at: number }

const iconCache = new Map<string, CacheEntry>()
const NULL_RETRY_MS = 60 * 1000

function isStaleFailure(entry: CacheEntry): boolean {
  return entry.url === null && Date.now() - entry.at > NULL_RETRY_MS
}

/** Synchronous read: undefined = not resolved (or a failure worth retrying). */
export function getCachedIcon(path: string): string | null | undefined {
  const entry = iconCache.get(path)
  if (!entry || isStaleFailure(entry)) return undefined
  return entry.url
}

export async function resolveAppIcon(path: string): Promise<string | null> {
  const entry = iconCache.get(path)
  if (entry && !isStaleFailure(entry)) return entry.url
  const dataUrl = await window.api.apps.getIcon(path)
  iconCache.set(path, { url: dataUrl, at: Date.now() })
  return dataUrl
}
