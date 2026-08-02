import { createHash, randomBytes } from 'crypto'
import { createServer, type Server } from 'http'
import { existsSync, readFileSync, rmSync, writeFileSync } from 'fs'
import { safeStorage, shell } from 'electron'
import type { AddressInfo } from 'net'
import type { CalendarEvent, GoogleCalendarState } from '../shared/types'
import { googleEventColor, nearestCalendarColor } from '../shared/calendarColors'
import { toRRuleLines } from '../shared/calendarRecurrence'
import { dataFile } from './store/paths'
import {
  applyGoogleSync,
  getStoredGoogleState,
  listCalendars,
  listPendingSyncEvents,
  markEventSynced,
  replaceGoogleCalendars,
  setStoredGoogleState,
  clearGoogleCalendarData,
  type GoogleEventInstance
} from './store/calendar'

// Google Calendar over OAuth 2.0 for *installed* apps: PKCE plus a loopback
// redirect on a random localhost port. That's the flow Google mandates for
// desktop clients — there's no server in this product to hold a redirect URI,
// and the custom `shibatrack://` scheme the Supabase login uses isn't accepted
// for Google desktop clients.
//
// Everything here runs in main, never the renderer: the tokens are secrets and
// belong behind the context bridge, and a background sync has to keep working
// while the window is closed (this app hides to the tray rather than quitting).

const AUTH_ENDPOINT = 'https://accounts.google.com/o/oauth2/v2/auth'
const TOKEN_ENDPOINT = 'https://oauth2.googleapis.com/token'
const REVOKE_ENDPOINT = 'https://oauth2.googleapis.com/revoke'
const USERINFO_ENDPOINT = 'https://www.googleapis.com/oauth2/v3/userinfo'
const API_BASE = 'https://www.googleapis.com/calendar/v3'

// `calendar` (not `calendar.readonly`) because the tab creates and edits events
// on Google calendars; `userinfo.email` only so the UI can say which account is
// connected instead of an anonymous "Connected".
const SCOPES = ['https://www.googleapis.com/auth/calendar', 'https://www.googleapis.com/auth/userinfo.email']

// Long enough for a real sign-in (including picking between accounts and a
// consent screen), short enough that an abandoned attempt doesn't leave a
// listening socket around forever.
const AUTH_TIMEOUT_MS = 5 * 60 * 1000

/** Shown verbatim in the Google Calendar dialog when Google refuses the sign-in.
 *  Kept here (not in the renderer) because it's the rejection reason attached to
 *  the OAuth failure itself. */
export const ACCESS_DENIED_MESSAGE =
  'Google blocked the sign-in. This usually means the OAuth client is still in "Testing" mode, which only admits accounts on its test-user list — open Audience in Google Cloud Console and press "Publish app", then try again. (If you cancelled the consent screen yourself, you can ignore this.)'

const tokenFile = (): string => dataFile('google-calendar-token.bin')
const credentialsFile = (): string => dataFile('google-oauth-client.bin')

type StoredTokens = {
  refreshToken: string
  accessToken: string | null
  /** Epoch ms at which accessToken stops being usable. */
  expiresAt: number
  account: string | null
}

type Credentials = {
  clientId: string
  /** Google issues one for "Desktop app" clients and its token endpoint expects
   *  it, but it is explicitly not treated as confidential for installed apps —
   *  PKCE is what actually protects the exchange. */
  clientSecret: string | null
}

// ---- Transient state (deliberately not persisted) ----
// `status` is derived from what's on disk on every read, so a restart never
// reports a stale "connecting"/"error" that no longer corresponds to anything.
let transientError: string | null = null
let syncingSince: number | null = null
let connecting = false

// ---- Encrypted at-rest helpers ----

function writeEncrypted(path: string, value: unknown): void {
  if (!safeStorage.isEncryptionAvailable()) {
    throw new Error('This system has no OS keychain available, so the Google connection cannot be stored securely.')
  }
  writeFileSync(path, safeStorage.encryptString(JSON.stringify(value)))
}

function readEncrypted<T>(path: string): T | null {
  try {
    if (!existsSync(path) || !safeStorage.isEncryptionAvailable()) return null
    return JSON.parse(safeStorage.decryptString(readFileSync(path))) as T
  } catch {
    // A corrupt or undecryptable blob (e.g. copied between machines) is treated
    // as "not connected" rather than a hard failure the user can't escape.
    return null
  }
}

// ---- Credentials ----

/** Credentials baked in at build time from `.env` (see .env.example). Optional:
 *  with none, the user supplies their own client ID in Settings. */
function envCredentials(): Credentials | null {
  // electron-vite substitutes MAIN_VITE_* at build time. ImportMetaEnv declares
  // only the framework's own keys, so the cast is how project-specific vars are
  // read — via `unknown`, since the two types don't structurally overlap.
  const env = import.meta.env as unknown as Record<string, string | undefined>
  const clientId = env.MAIN_VITE_GOOGLE_CLIENT_ID
  if (!clientId) return null
  return { clientId, clientSecret: env.MAIN_VITE_GOOGLE_CLIENT_SECRET ?? null }
}

function storedCredentials(): Credentials | null {
  return readEncrypted<Credentials>(credentialsFile())
}

/** User-supplied credentials win over the build's, so someone can point the app
 *  at their own Google Cloud project even on a build that ships defaults. */
function resolveCredentials(): Credentials | null {
  return storedCredentials() ?? envCredentials()
}

export function setGoogleCredentials(clientId: string, clientSecret: string): void {
  const trimmedId = clientId.trim()
  if (!trimmedId) throw new Error('A client ID is required.')
  writeEncrypted(credentialsFile(), { clientId: trimmedId, clientSecret: clientSecret.trim() || null })
  transientError = null
}

export function clearGoogleCredentials(): void {
  rmSync(credentialsFile(), { force: true })
}

// ---- Tokens ----

function storedTokens(): StoredTokens | null {
  return readEncrypted<StoredTokens>(tokenFile())
}

function saveTokens(tokens: StoredTokens): void {
  writeEncrypted(tokenFile(), tokens)
}

function clearTokens(): void {
  rmSync(tokenFile(), { force: true })
}

export function isGoogleConnected(): boolean {
  return storedTokens() !== null
}

export function getGoogleCalendarState(): GoogleCalendarState {
  const credentials = resolveCredentials()
  const tokens = storedTokens()
  const stored = getStoredGoogleState()

  const status: GoogleCalendarState['status'] = connecting
    ? 'connecting'
    : transientError
      ? 'error'
      : tokens
        ? 'connected'
        : 'disconnected'

  return {
    status,
    account: tokens?.account ?? stored.account,
    lastSyncedAt: stored.lastSyncedAt,
    syncingSince,
    message: transientError,
    configured: credentials !== null,
    customCredentials: storedCredentials() !== null
  }
}

// ---- OAuth (PKCE + loopback) ----

function base64Url(buffer: Buffer): string {
  return buffer.toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '')
}

const RESULT_PAGE = (heading: string, body: string): string => `<!doctype html>
<html><head><meta charset="utf-8"><title>Shiba Track</title>
<style>
  body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif; background: #f7f7f8;
         color: #17171a; display: grid; place-items: center; height: 100vh; margin: 0; }
  .card { background: #fff; padding: 2.5rem 3rem; border-radius: 18px; text-align: center;
          box-shadow: 0 8px 24px rgba(15,15,20,.1); max-width: 26rem; }
  h1 { font-size: 1.15rem; margin: 0 0 .5rem; }
  p { color: #4b4b54; margin: 0; line-height: 1.5; font-size: .9rem; }
</style></head>
<body><div class="card"><h1>${heading}</h1><p>${body}</p></div></body></html>`

type LoopbackHandle = {
  redirectUri: string
  /** Resolves with the authorization code, or rejects on error/timeout. */
  code: Promise<string>
  close: () => void
}

/** Listen on an ephemeral loopback port for Google's redirect. The port has to
 *  be known before the auth URL is built (it's part of redirect_uri), which is
 *  why the server starts first and the URL is opened afterwards. */
function startLoopbackServer(expectedState: string): Promise<LoopbackHandle> {
  return new Promise((resolveServer, rejectServer) => {
    let server: Server
    let settle: { resolve: (code: string) => void; reject: (error: Error) => void } | null = null
    let timeout: NodeJS.Timeout

    const code = new Promise<string>((resolve, reject) => {
      settle = { resolve, reject }
    })

    const close = (): void => {
      clearTimeout(timeout)
      server.close()
    }

    server = createServer((request, response) => {
      const url = new URL(request.url ?? '/', 'http://127.0.0.1')
      if (url.pathname !== '/oauth2callback') {
        response.writeHead(404).end()
        return
      }

      const error = url.searchParams.get('error')
      const returnedCode = url.searchParams.get('code')
      const returnedState = url.searchParams.get('state')

      // Bind the response to *our* request. Without this check any page the user
      // visits could hit this port and hand us a code from another client.
      if (returnedState !== expectedState) {
        response.writeHead(400, { 'Content-Type': 'text/html' })
        response.end(RESULT_PAGE('Something went wrong', 'The sign-in response did not match this request.'))
        settle?.reject(new Error('OAuth state mismatch — the sign-in response was discarded.'))
        close()
        return
      }

      if (error || !returnedCode) {
        // `access_denied` covers both "the user clicked Cancel" and the far more
        // confusing case where Google blocks the sign-in outright because the
        // OAuth client is still in Testing mode and this account isn't on its
        // test-user list. The consent screen says "Access blocked: … has not
        // completed the Google verification process", which sounds like the app
        // is broken rather than a one-checkbox project setting — so the message
        // names the fix instead of just relaying the code.
        response.writeHead(400, { 'Content-Type': 'text/html' })
        response.end(
          RESULT_PAGE(
            'Sign-in not completed',
            'You can close this tab and return to Shiba Track, where the reason is explained.'
          )
        )
        settle?.reject(new Error(error === 'access_denied' ? ACCESS_DENIED_MESSAGE : (error ?? 'No code returned.')))
        close()
        return
      }

      response.writeHead(200, { 'Content-Type': 'text/html' })
      response.end(RESULT_PAGE('Google Calendar connected', 'You can close this tab and return to Shiba Track.'))
      settle?.resolve(returnedCode)
      close()
    })

    server.on('error', (error) => rejectServer(error))

    // Port 0 asks the OS for any free port; Google accepts any loopback port for
    // desktop clients, so nothing has to be pre-registered.
    server.listen(0, '127.0.0.1', () => {
      const { port } = server.address() as AddressInfo
      timeout = setTimeout(() => {
        settle?.reject(new Error('Timed out waiting for Google sign-in.'))
        server.close()
      }, AUTH_TIMEOUT_MS)
      resolveServer({ redirectUri: `http://127.0.0.1:${port}/oauth2callback`, code, close })
    })
  })
}

type TokenResponse = {
  access_token?: string
  refresh_token?: string
  expires_in?: number
  error?: string
  error_description?: string
}

async function postToken(body: Record<string, string>): Promise<TokenResponse> {
  const response = await fetch(TOKEN_ENDPOINT, {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams(body).toString()
  })
  const json = (await response.json()) as TokenResponse
  if (!response.ok || json.error) {
    throw new Error(json.error_description || json.error || `Token request failed (${response.status})`)
  }
  return json
}

async function fetchAccountEmail(accessToken: string): Promise<string | null> {
  try {
    const response = await fetch(USERINFO_ENDPOINT, { headers: { Authorization: `Bearer ${accessToken}` } })
    if (!response.ok) return null
    const json = (await response.json()) as { email?: string }
    return json.email ?? null
  } catch {
    // Purely cosmetic — a missing email must never fail the connection.
    return null
  }
}

export async function connectGoogle(): Promise<GoogleCalendarState> {
  if (connecting) throw new Error('A Google sign-in is already in progress.')
  const credentials = resolveCredentials()
  if (!credentials) {
    throw new Error('No Google OAuth client is configured. Add a client ID in Settings to connect.')
  }

  connecting = true
  transientError = null
  let loopback: LoopbackHandle | null = null

  try {
    const state = base64Url(randomBytes(24))
    const codeVerifier = base64Url(randomBytes(48))
    const codeChallenge = base64Url(createHash('sha256').update(codeVerifier).digest())

    loopback = await startLoopbackServer(state)

    const authUrl = new URL(AUTH_ENDPOINT)
    authUrl.searchParams.set('client_id', credentials.clientId)
    authUrl.searchParams.set('redirect_uri', loopback.redirectUri)
    authUrl.searchParams.set('response_type', 'code')
    authUrl.searchParams.set('scope', SCOPES.join(' '))
    authUrl.searchParams.set('state', state)
    authUrl.searchParams.set('code_challenge', codeChallenge)
    authUrl.searchParams.set('code_challenge_method', 'S256')
    // A refresh token is only issued with access_type=offline, and Google only
    // re-issues it on an explicit consent prompt — without both, reconnecting an
    // already-approved account yields an access token that dies in an hour and
    // no way to renew it.
    authUrl.searchParams.set('access_type', 'offline')
    authUrl.searchParams.set('prompt', 'consent')

    await shell.openExternal(authUrl.toString())

    const code = await loopback.code
    const tokens = await postToken({
      code,
      client_id: credentials.clientId,
      ...(credentials.clientSecret ? { client_secret: credentials.clientSecret } : {}),
      redirect_uri: loopback.redirectUri,
      grant_type: 'authorization_code',
      code_verifier: codeVerifier
    })

    if (!tokens.refresh_token) {
      throw new Error('Google did not return a refresh token. Remove the app from your Google account permissions and try again.')
    }

    const account = tokens.access_token ? await fetchAccountEmail(tokens.access_token) : null
    saveTokens({
      refreshToken: tokens.refresh_token,
      accessToken: tokens.access_token ?? null,
      expiresAt: Date.now() + (tokens.expires_in ?? 3600) * 1000,
      account
    })
    setStoredGoogleState({ account })
    return getGoogleCalendarState()
  } catch (error) {
    transientError = error instanceof Error ? error.message : String(error)
    return getGoogleCalendarState()
  } finally {
    loopback?.close()
    connecting = false
  }
}

export async function disconnectGoogle(): Promise<GoogleCalendarState> {
  const tokens = storedTokens()
  if (tokens) {
    try {
      // Best-effort: the local tokens are cleared either way, so a failure here
      // (offline, already revoked) must not block disconnecting.
      await fetch(REVOKE_ENDPOINT, {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: new URLSearchParams({ token: tokens.refreshToken }).toString()
      })
    } catch {
      /* ignored on purpose — see above */
    }
  }
  clearTokens()
  clearGoogleCalendarData()
  transientError = null
  return getGoogleCalendarState()
}

/** A usable access token, refreshed if it's expired or about to be. */
async function accessToken(force = false): Promise<string> {
  const tokens = storedTokens()
  if (!tokens) throw new Error('Google Calendar is not connected.')
  // 60s of slack so a token can't expire between this check and the request.
  if (!force && tokens.accessToken && tokens.expiresAt - Date.now() > 60_000) return tokens.accessToken

  const credentials = resolveCredentials()
  if (!credentials) throw new Error('No Google OAuth client is configured.')

  const refreshed = await postToken({
    client_id: credentials.clientId,
    ...(credentials.clientSecret ? { client_secret: credentials.clientSecret } : {}),
    refresh_token: tokens.refreshToken,
    grant_type: 'refresh_token'
  })
  if (!refreshed.access_token) throw new Error('Google did not return an access token.')

  saveTokens({
    ...tokens,
    accessToken: refreshed.access_token,
    expiresAt: Date.now() + (refreshed.expires_in ?? 3600) * 1000
  })
  return refreshed.access_token
}

class GoogleApiError extends Error {
  constructor(
    message: string,
    readonly status: number
  ) {
    super(message)
    this.name = 'GoogleApiError'
  }
}

async function api<T>(path: string, init: RequestInit = {}, retryOn401 = true): Promise<T> {
  const token = await accessToken()
  const response = await fetch(`${API_BASE}${path}`, {
    ...init,
    headers: {
      ...(init.headers ?? {}),
      Authorization: `Bearer ${token}`,
      'Content-Type': 'application/json'
    }
  })

  // A 401 with a token we believed was valid means it was revoked or invalidated
  // early; one forced refresh distinguishes "expired" from "actually revoked".
  if (response.status === 401 && retryOn401) {
    await accessToken(true)
    return api<T>(path, init, false)
  }

  if (!response.ok) {
    let detail = `${response.status} ${response.statusText}`
    try {
      const json = (await response.json()) as { error?: { message?: string } }
      if (json.error?.message) detail = json.error.message
    } catch {
      /* non-JSON error body — the status line is enough */
    }
    throw new GoogleApiError(detail, response.status)
  }

  if (response.status === 204) return undefined as T
  return (await response.json()) as T
}

// ---- Mapping between Google's JSON and our shapes ----

/** 'YYYY-MM-DD' → local midnight. All-day events are calendar-day facts, so
 *  parsing them as UTC would shift them a day for anyone west of Greenwich. */
function parseAllDayDate(date: string): number {
  const [year, month, day] = date.split('-').map(Number)
  return new Date(year, (month ?? 1) - 1, day ?? 1, 0, 0, 0, 0).getTime()
}

function localDateString(ms: number): string {
  const date = new Date(ms)
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}-${String(date.getDate()).padStart(2, '0')}`
}

type GoogleApiEvent = {
  id: string
  status?: string
  summary?: string
  description?: string
  location?: string
  colorId?: string
  updated?: string
  recurringEventId?: string
  start?: { date?: string; dateTime?: string }
  end?: { date?: string; dateTime?: string }
  reminders?: { useDefault?: boolean; overrides?: { method: string; minutes: number }[] }
}

function mapInstance(raw: GoogleApiEvent, calendarDefaults: number[]): GoogleEventInstance | null {
  const cancelled = raw.status === 'cancelled'
  const startDate = raw.start?.date
  const endDate = raw.end?.date
  const allDay = Boolean(startDate)

  let startMs: number
  let endMs: number
  if (allDay) {
    startMs = parseAllDayDate(startDate as string)
    // Google's all-day end date is already exclusive, which matches how endMs is
    // stored here, so it carries over untouched.
    endMs = endDate ? parseAllDayDate(endDate) : startMs + 24 * 60 * 60 * 1000
  } else {
    const startIso = raw.start?.dateTime
    const endIso = raw.end?.dateTime
    if (!startIso) return null
    startMs = Date.parse(startIso)
    endMs = endIso ? Date.parse(endIso) : startMs + 60 * 60 * 1000
    if (Number.isNaN(startMs) || Number.isNaN(endMs)) return null
  }

  const reminders = raw.reminders
  const reminderMinutes = reminders?.useDefault
    ? calendarDefaults
    : (reminders?.overrides ?? []).map((override) => override.minutes)

  return {
    googleEventId: raw.id,
    recurringEventId: raw.recurringEventId ?? null,
    title: raw.summary?.trim() || '(No title)',
    description: raw.description ?? '',
    location: raw.location ?? '',
    allDay,
    startMs,
    endMs,
    reminderMinutes: [...new Set(reminderMinutes)].sort((a, b) => a - b),
    googleUpdatedAt: raw.updated ? Date.parse(raw.updated) : null,
    color: googleEventColor(raw.colorId),
    cancelled
  }
}

function toGoogleBody(event: CalendarEvent): Record<string, unknown> {
  const timeZone = Intl.DateTimeFormat().resolvedOptions().timeZone
  return {
    summary: event.title,
    description: event.description || undefined,
    location: event.location || undefined,
    start: event.allDay
      ? { date: localDateString(event.startMs) }
      : { dateTime: new Date(event.startMs).toISOString(), timeZone },
    end: event.allDay
      ? { date: localDateString(event.endMs) }
      : { dateTime: new Date(event.endMs).toISOString(), timeZone },
    recurrence: event.recurrence ? toRRuleLines(event.recurrence) : undefined,
    reminders: {
      useDefault: false,
      overrides: event.reminderMinutes.map((minutes) => ({ method: 'popup', minutes }))
    }
  }
}

// ---- Calendar list ----

type GoogleCalendarListEntry = {
  id: string
  summary?: string
  summaryOverride?: string
  backgroundColor?: string
  accessRole?: string
  primary?: boolean
  deleted?: boolean
  defaultReminders?: { method: string; minutes: number }[]
}

async function fetchCalendarList(): Promise<GoogleCalendarListEntry[]> {
  const entries: GoogleCalendarListEntry[] = []
  let pageToken: string | undefined
  do {
    const query = new URLSearchParams({ maxResults: '250', showDeleted: 'false' })
    if (pageToken) query.set('pageToken', pageToken)
    const page = await api<{ items?: GoogleCalendarListEntry[]; nextPageToken?: string }>(
      `/users/me/calendarList?${query}`
    )
    entries.push(...(page.items ?? []))
    pageToken = page.nextPageToken
  } while (pageToken)
  return entries.filter((entry) => !entry.deleted)
}

async function fetchEvents(
  googleCalendarId: string,
  windowStartMs: number,
  windowEndMs: number,
  calendarDefaults: number[]
): Promise<GoogleEventInstance[]> {
  const instances: GoogleEventInstance[] = []
  let pageToken: string | undefined
  do {
    const query = new URLSearchParams({
      // Expanding recurring events server-side is why this app needs no RRULE
      // *parser*: every row that arrives is already a concrete instance.
      singleEvents: 'true',
      orderBy: 'startTime',
      maxResults: '2500',
      timeMin: new Date(windowStartMs).toISOString(),
      timeMax: new Date(windowEndMs).toISOString()
    })
    if (pageToken) query.set('pageToken', pageToken)
    const page = await api<{ items?: GoogleApiEvent[]; nextPageToken?: string }>(
      `/calendars/${encodeURIComponent(googleCalendarId)}/events?${query}`
    )
    for (const raw of page.items ?? []) {
      const mapped = mapInstance(raw, calendarDefaults)
      if (mapped) instances.push(mapped)
    }
    pageToken = page.nextPageToken
  } while (pageToken)
  return instances
}

// ---- Writes ----

/** Create or update the event upstream. Returns the Google event id. */
export async function pushEvent(event: CalendarEvent, googleCalendarId: string): Promise<string> {
  const body = JSON.stringify(toGoogleBody(event))
  const path = `/calendars/${encodeURIComponent(googleCalendarId)}/events`

  if (event.googleEventId) {
    try {
      const updated = await api<{ id: string; updated?: string }>(
        `${path}/${encodeURIComponent(event.googleEventId)}`,
        { method: 'PATCH', body }
      )
      markEventSynced(event.id, updated.id, updated.updated ? Date.parse(updated.updated) : null)
      return updated.id
    } catch (error) {
      // Gone upstream (deleted in Google while we held an edit): re-create it
      // rather than dropping the user's event on the floor.
      if (!(error instanceof GoogleApiError) || (error.status !== 404 && error.status !== 410)) throw error
    }
  }

  const created = await api<{ id: string; updated?: string }>(path, { method: 'POST', body })
  markEventSynced(event.id, created.id, created.updated ? Date.parse(created.updated) : null)
  return created.id
}

export async function deleteRemoteEvent(googleCalendarId: string, googleEventId: string): Promise<void> {
  try {
    await api<void>(`/calendars/${encodeURIComponent(googleCalendarId)}/events/${encodeURIComponent(googleEventId)}`, {
      method: 'DELETE'
    })
  } catch (error) {
    // Already gone is success as far as the caller is concerned.
    if (error instanceof GoogleApiError && (error.status === 404 || error.status === 410)) return
    throw error
  }
}

/** Flush local edits that never reached Google (made offline, or a failed push). */
async function pushPendingEvents(): Promise<void> {
  const calendars = listCalendars()
  for (const event of listPendingSyncEvents()) {
    const calendar = calendars.find((entry) => entry.id === event.calendarId)
    if (!calendar?.googleId || calendar.readOnly) continue
    try {
      await pushEvent(event, calendar.googleId)
    } catch (error) {
      // Leave it pending and try again next sync; one bad event shouldn't stop
      // the rest of the sync from running.
      console.error(`Failed to push calendar event ${event.id}:`, error)
    }
  }
}

// ---- Sync ----

/**
 * Pull the account's calendars and their events for a window, after flushing any
 * local edits. Only *visible* Google calendars are fetched — an account can be
 * subscribed to a dozen holiday calendars, and paying for them on every sync
 * when they're hidden is waste. The renderer re-syncs when one is switched on.
 */
export async function syncGoogleCalendar(windowStartMs: number, windowEndMs: number): Promise<GoogleCalendarState> {
  if (!isGoogleConnected()) return getGoogleCalendarState()
  if (syncingSince !== null) return getGoogleCalendarState()

  syncingSince = Date.now()
  try {
    await pushPendingEvents()

    const remote = await fetchCalendarList()
    const defaultsByGoogleId = new Map<string, number[]>()
    for (const entry of remote) {
      defaultsByGoogleId.set(entry.id, (entry.defaultReminders ?? []).map((reminder) => reminder.minutes))
    }

    const calendars = replaceGoogleCalendars(
      remote.map((entry) => ({
        googleId: entry.id,
        name: entry.summaryOverride?.trim() || entry.summary?.trim() || entry.id,
        color: nearestCalendarColor(entry.backgroundColor),
        // 'reader' / 'freeBusyReader' can't be written to, so the UI must not
        // offer editing on them.
        readOnly: entry.accessRole !== 'owner' && entry.accessRole !== 'writer',
        primary: entry.primary === true
      }))
    )

    for (const calendar of calendars) {
      if (calendar.source !== 'google' || !calendar.googleId || !calendar.visible) continue
      const instances = await fetchEvents(
        calendar.googleId,
        windowStartMs,
        windowEndMs,
        defaultsByGoogleId.get(calendar.googleId) ?? []
      )
      applyGoogleSync(calendar.id, instances, windowStartMs, windowEndMs)
    }

    setStoredGoogleState({ lastSyncedAt: Date.now() })
    transientError = null
  } catch (error) {
    transientError = error instanceof Error ? error.message : String(error)
  } finally {
    syncingSince = null
  }
  return getGoogleCalendarState()
}
