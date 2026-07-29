// Drives the WakaTime history import from the renderer, because the Supabase
// session (and therefore the ability to call the edge function) lives here.
//
// Every WakaTime request happens inside the edge function, never here — that's
// the whole point. If this file fetched WakaTime directly it could report any
// number it liked to the leaderboard, so all it ever sends is the user's API key
// and all it ever receives is the aggregated result.

import type { ImportedCodingDay, WakaTimeImportSummary } from '@shared/types'
import { supabase } from '../supabase/client'

const FUNCTION_NAME = 'wakatime-import'
const POLL_INTERVAL_MS = 5000

type StartResponse = { dumpId: string | null; percent: number }
type PollResponse = { percent: number; ready: boolean }
type FinishResponse = { days: ImportedCodingDay[]; summary: WakaTimeImportSummary }
type StatusResponse = { imported: boolean; summary: WakaTimeImportSummary | null }

/** Errors that are the user's to fix get a plain-language message; everything
 * else keeps the server's text so support can act on it. */
export class WakaTimeImportError extends Error {}

async function invoke<T>(action: string, body: Record<string, unknown>): Promise<T> {
  const { data, error } = await supabase.functions.invoke(FUNCTION_NAME, { body: { action, ...body } })
  if (error) {
    // supabase-js hides the function's own error body behind a generic message,
    // so read it off the response when there is one.
    const detail = await readErrorDetail(error)
    throw new WakaTimeImportError(detail ?? friendlyMessage(error.message))
  }
  if (data && typeof data === 'object' && 'error' in data) {
    throw new WakaTimeImportError(friendlyMessage(String((data as { error: unknown }).error)))
  }
  return data as T
}

async function readErrorDetail(error: unknown): Promise<string | null> {
  const context = (error as { context?: { json?: () => Promise<unknown> } }).context
  if (!context?.json) return null
  try {
    const body = (await context.json()) as { error?: string }
    return body?.error ? friendlyMessage(body.error) : null
  } catch {
    return null
  }
}

function friendlyMessage(raw: string): string {
  const text = raw.toLowerCase()
  if (text.includes('401') || text.includes('unauthorized') || text.includes('invalid api key'))
    return "That key didn't work. Copy the whole key from wakatime.com/api-key and try again."
  if (text.includes('already imported'))
    return 'Your WakaTime history has already been imported — it can only be done once.'
  // supabase-js reports a missing function as a *fetch* failure, not a 404: the
  // gateway's 404 carries no CORS headers, so the browser blocks the response
  // before the status is readable. Say so plainly instead of blaming the network.
  if (text.includes('failed to send a request') || text.includes('not found'))
    return 'The import service isn’t deployed yet — run "supabase functions deploy wakatime-import" (see docs/wakatime-import-plan.md).'
  if (text.includes('failed to fetch') || text.includes('network'))
    return "Couldn't reach the server. Check your connection and try again."
  return raw
}

export async function fetchImportStatus(): Promise<StatusResponse> {
  return invoke<StatusResponse>('status', {})
}

/**
 * Runs the whole import: asks WakaTime (server-side) to build a data dump, waits
 * for it, then has the server aggregate and write the leaderboard row.
 * `onProgress` fires as the dump builds so the UI can show real progress.
 */
export async function runImport(
  apiKey: string,
  firstTrackedDate: string,
  onProgress: (dumpId: string | null, percent: number) => void,
  shouldContinue: () => boolean
): Promise<FinishResponse> {
  const start = await invoke<StartResponse>('start', { apiKey, firstTrackedDate })
  onProgress(start.dumpId, start.percent)

  let percent = start.percent
  while (percent < 100) {
    if (!shouldContinue()) throw new WakaTimeImportError('paused')
    await delay(POLL_INTERVAL_MS)
    if (!shouldContinue()) throw new WakaTimeImportError('paused')
    const poll = await invoke<PollResponse>('poll', { apiKey, dumpId: start.dumpId })
    percent = poll.percent
    onProgress(start.dumpId, percent)
    if (poll.ready) break
  }

  return invoke<FinishResponse>('finish', { apiKey, firstTrackedDate, dumpId: start.dumpId })
}

/** Resumes polling a dump that was already requested in an earlier app session. */
export async function resumeImport(
  apiKey: string,
  firstTrackedDate: string,
  dumpId: string | null,
  onProgress: (dumpId: string | null, percent: number) => void,
  shouldContinue: () => boolean
): Promise<FinishResponse> {
  let ready = false
  while (!ready) {
    if (!shouldContinue()) throw new WakaTimeImportError('paused')
    const poll = await invoke<PollResponse>('poll', { apiKey, dumpId })
    onProgress(dumpId, poll.percent)
    ready = poll.ready
    if (!ready) await delay(POLL_INTERVAL_MS)
  }
  return invoke<FinishResponse>('finish', { apiKey, firstTrackedDate, dumpId })
}

function delay(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms))
}
