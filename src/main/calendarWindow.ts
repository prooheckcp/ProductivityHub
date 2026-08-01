// The time span a Google sync covers.
//
// Google expands recurring events server-side, so the window is a direct cost:
// every extra month is more instances to fetch and store. Six months back keeps
// "what did I do in the spring" answerable, a year forward covers anything
// anyone actually schedules ahead. The renderer asks for a wider window on
// demand when the user navigates outside this one.

const MONTH_MS = 30 * 24 * 60 * 60 * 1000

export const SYNC_WINDOW_PAST_MS = 6 * MONTH_MS
export const SYNC_WINDOW_FUTURE_MS = 12 * MONTH_MS

export function defaultSyncWindow(): { startMs: number; endMs: number } {
  const now = Date.now()
  return { startMs: now - SYNC_WINDOW_PAST_MS, endMs: now + SYNC_WINDOW_FUTURE_MS }
}
