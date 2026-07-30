// WakaTime history import — server side.
//
// This function exists for exactly one reason: the numbers must not come from
// the client. If Electron fetched WakaTime and posted totals, a patched app (or
// plain curl with the anon key) could claim any figure it liked, and the growth
// cap in validate_leaderboard_update is specifically designed to reject
// backfilled history. So the API key is the only thing the client contributes;
// every WakaTime request, the aggregation, and the leaderboard write happen here
// under the service role.
//
// Deploy without the CLI: Supabase dashboard → Edge Functions → Deploy a new
// function → Via editor, name it `wakatime-import`, paste this file, turn OFF
// "Verify JWT", deploy. This file is deliberately self-contained so that works.
// No secrets to set — SUPABASE_URL / SUPABASE_ANON_KEY / SUPABASE_SERVICE_ROLE_KEY
// are injected into every edge function automatically.
//
// CLI equivalent: supabase functions deploy wakatime-import --no-verify-jwt
//
// Disabling JWT verification is required, not a shortcut. The CORS preflight OPTIONS request
// carries no Authorization header, so the platform's JWT gate would reject it
// before this code runs — and a blocked preflight surfaces in the client as
// "Failed to send a request to the Edge function", with no hint of the cause.
// Nothing is weakened: the caller is authenticated below with getUser() against
// their own JWT and anonymous callers get a 401, so authorization moves into this
// function rather than disappearing.
//
// Actions (POST body `{ action, ... }`):
//   status  → has this user already imported?
//   start   → ask WakaTime to build a daily data dump
//   poll    → how far along is the dump?
//   finish  → download, aggregate, write leaderboard + import record

import { createClient } from 'jsr:@supabase/supabase-js@2'

const WAKATIME_API = 'https://wakatime.com/api/v1'
const MS_PER_SECOND = 1000

// ---------------------------------------------------------------------------
// Language translation. Kept inline rather than in its own module so this file
// can be pasted straight into the Supabase dashboard's function editor — one
// file, one copy, no drift.
//
// WakaTime's vocabulary and ours disagree four ways, and a naive string compare
// would silently bin real hours for each: renamed ('Batchfile' vs our 'Batch'),
// many-to-one ('Bash'/'ZSH'/'ShellSession' → 'Shell'), dialects we fold
// ('JSX' → 'JavaScript', since we resolve .jsx that way), and casing noise —
// WakaTime's own language list ships true duplicates like 'Swig'/'SWIG' and
// 'reStructuredText'/'ReStructuredText'.
//
// ONE SYNC POINT: CANONICAL_LANGUAGES mirrors the values of
// EXTENSION_LANGUAGE_MAP in src/shared/languageExtensions.ts by hand (Deno can't
// import the app's extensionless modules). A language added there but not here
// gets its imported time reported as "skipped" rather than counted.
// See docs/wakatime-import-plan.md §3.
// ---------------------------------------------------------------------------

const CANONICAL_LANGUAGES: string[] = [
  'TypeScript', 'JavaScript', 'Python', 'Java', 'C', 'C++', 'C#', 'Go', 'Rust', 'Ruby', 'PHP',
  'Swift', 'Kotlin', 'Dart', 'HTML', 'CSS', 'SCSS', 'Sass', 'Less', 'JSON', 'YAML', 'Markdown',
  'Shell', 'SQL', 'Vue', 'XML', 'Lua', 'Luau', 'Perl', 'R', 'Scala', 'Haskell', 'Elixir', 'Clojure',
  'ClojureScript', 'PowerShell', 'Objective-C', 'Objective-C++', 'Dockerfile', 'TOML', 'INI',
  'Batch', 'Gradle', 'Groovy', 'Visual Basic', 'F#', 'Elm', 'Erlang', 'Julia', 'Nim', 'Zig',
  'Protocol Buffers', 'GraphQL', 'Terraform', 'Svelte', 'Astro'
]

/** Lowercase and strip punctuation, keeping `+` and `#` so C++/C# stay distinct
 * from C. Also what makes matching immune to WakaTime's case-duplicates. */
function normalizeKey(name: string): string {
  return name.toLowerCase().replace(/[^a-z0-9+#]/g, '')
}

const ALIASES: Record<string, string> = {
  batchfile: 'Batch',
  protocolbuffer: 'Protocol Buffers',
  protocolbuffers: 'Protocol Buffers',
  vbnet: 'Visual Basic',
  visualbasicnet: 'Visual Basic',
  docker: 'Dockerfile',

  bash: 'Shell',
  sh: 'Shell',
  shellscript: 'Shell',
  shellsession: 'Shell',
  zsh: 'Shell',
  fish: 'Shell',
  tsql: 'SQL',
  transactsql: 'SQL',
  plsql: 'SQL',
  mysql: 'SQL',
  sqlpl: 'SQL',
  structuredquerylanguage: 'SQL',
  json5: 'JSON',
  jsonwithcomments: 'JSON',
  jsonc: 'JSON',
  gradleconfig: 'Gradle',
  gradlekotlindsl: 'Gradle',
  rmarkdown: 'Markdown',
  worldofwarcraftlua: 'Lua',
  micropython: 'Python',

  jsx: 'JavaScript',
  tsx: 'TypeScript',
  javascriptreact: 'JavaScript',
  typescriptreact: 'TypeScript',
  ecmascript: 'JavaScript',
  vuejs: 'Vue',
  objectivec: 'Objective-C',
  'objectivec++': 'Objective-C++',
  csharp: 'C#',
  cpp: 'C++',
  golang: 'Go',
  yml: 'YAML'
}

const CANONICAL_BY_KEY: Record<string, string> = Object.fromEntries(
  CANONICAL_LANGUAGES.map((language) => [normalizeKey(language), language])
)

/** Our canonical name for a WakaTime language, or null when we don't track it.
 * Null means the time is reported back as "skipped", never silently dropped. */
function resolveWakaTimeLanguage(wakatimeName: string): string | null {
  const key = normalizeKey(wakatimeName.trim())
  if (key.length === 0) return null
  return ALIASES[key] ?? CANONICAL_BY_KEY[key] ?? null
}

type WakaTimeDump = {
  id: string
  status: string
  percent_complete?: number
  download_url?: string | null
  type?: string
}

type DumpDay = {
  date: string
  languages?: { name: string; total_seconds: number }[]
}

type ImportedCodingDay = { date: string; language: string; ms: number }

function json(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json', ...corsHeaders }
  })
}

const corsHeaders = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Headers': 'authorization, x-client-info, apikey, content-type'
}

function wakatimeHeaders(apiKey: string): HeadersInit {
  // WakaTime takes the raw API key as HTTP Basic auth with an empty password.
  return { Authorization: `Basic ${btoa(apiKey)}` }
}

async function wakatimeFetch(path: string, apiKey: string, init: RequestInit = {}): Promise<Response> {
  const response = await fetch(`${WAKATIME_API}${path}`, {
    ...init,
    headers: { ...wakatimeHeaders(apiKey), ...(init.headers ?? {}) }
  })
  if (response.status === 401 || response.status === 403) {
    throw new Error('invalid api key')
  }
  return response
}

/**
 * The `daily` dump we should be working with. WakaTime doesn't document the
 * ordering of this list, so rather than trusting `[0]` we prefer a completed
 * dump that still has a download URL, then fall back to whatever is building.
 *
 * Picking an older completed dump is harmless: we only ever read days from
 * before the cutoff, so a dump missing the last few days loses nothing.
 */
async function latestDump(apiKey: string): Promise<WakaTimeDump | null> {
  const response = await wakatimeFetch('/users/current/data_dumps', apiKey)
  if (!response.ok) throw new Error(`WakaTime returned ${response.status} listing data dumps`)
  const body = (await response.json()) as { data?: WakaTimeDump[] }
  const dumps = (body.data ?? []).filter((dump) => (dump.type ?? 'daily') === 'daily')
  if (dumps.length === 0) return null
  return dumps.find((dump) => dumpReady(dump)) ?? dumps.find((dump) => dump.status?.toLowerCase() !== 'expired') ?? null
}

function dumpPercent(dump: WakaTimeDump | null): number {
  if (!dump) return 0
  if (dump.status?.toLowerCase() === 'completed') return 100
  return Math.max(0, Math.min(99, dump.percent_complete ?? 0))
}

function dumpReady(dump: WakaTimeDump | null): boolean {
  return Boolean(dump && dump.status?.toLowerCase() === 'completed' && dump.download_url)
}

/**
 * The cutoff: nothing on or after this date is imported.
 *
 * `min(client-proposed, account created)` is what makes this safe. Account
 * creation is the only date the server knows independently, and taking the
 * minimum means a tampered client can only ever move the cutoff earlier — i.e.
 * import less. The boundary day itself is excluded (days are filtered strictly
 * `< cutoff`) because the app may have tracked only part of it.
 */
function resolveCutoff(clientDate: unknown, accountCreatedAt: string): string {
  const accountDate = accountCreatedAt.slice(0, 10)
  const proposed = typeof clientDate === 'string' && /^\d{4}-\d{2}-\d{2}$/.test(clientDate) ? clientDate : null
  if (!proposed) return accountDate
  return proposed < accountDate ? proposed : accountDate
}

/** Sum the dump into (date, language) buckets, translating WakaTime's language
 * vocabulary into ours and tallying whatever we can't map so the user can be
 * told rather than silently shortchanged. */
function aggregate(days: DumpDay[], cutoffDate: string): {
  imported: ImportedCodingDay[]
  totalMs: number
  skippedMs: number
  dayCount: number
} {
  const imported: ImportedCodingDay[] = []
  let totalMs = 0
  let skippedMs = 0
  const seenDates = new Set<string>()

  for (const day of days) {
    if (typeof day?.date !== 'string' || day.date >= cutoffDate) continue
    for (const entry of day.languages ?? []) {
      const ms = Math.round((entry?.total_seconds ?? 0) * MS_PER_SECOND)
      if (ms <= 0) continue
      const language = resolveWakaTimeLanguage(entry.name ?? '')
      if (!language) {
        skippedMs += ms
        continue
      }
      imported.push({ date: day.date, language, ms })
      totalMs += ms
      seenDates.add(day.date)
    }
  }

  // Collapse duplicates — WakaTime shouldn't emit a language twice in one day,
  // but our folding does (JSX + JavaScript, Bash + ZSH, TSQL + SQL all merge).
  const merged = new Map<string, ImportedCodingDay>()
  for (const entry of imported) {
    const key = `${entry.date}|${entry.language}`
    const existing = merged.get(key)
    if (existing) existing.ms += entry.ms
    else merged.set(key, { ...entry })
  }

  return { imported: [...merged.values()], totalMs, skippedMs, dayCount: seenDates.size }
}

function topLanguages(days: ImportedCodingDay[], limit = 5): { language: string; ms: number }[] {
  const totals = new Map<string, number>()
  for (const day of days) totals.set(day.language, (totals.get(day.language) ?? 0) + day.ms)
  return [...totals.entries()]
    .map(([language, ms]) => ({ language, ms }))
    .sort((a, b) => b.ms - a.ms)
    .slice(0, limit)
}

Deno.serve(async (request: Request): Promise<Response> => {
  if (request.method === 'OPTIONS') return new Response('ok', { headers: corsHeaders })

  const supabaseUrl = Deno.env.get('SUPABASE_URL')!
  const serviceRoleKey = Deno.env.get('SERVICE_ROLE_KEY') ?? Deno.env.get('SUPABASE_SERVICE_ROLE_KEY')!
  const authHeader = request.headers.get('Authorization') ?? ''

  // Identify the caller from their own JWT; never trust a user id in the body.
  const asUser = createClient(supabaseUrl, Deno.env.get('SUPABASE_ANON_KEY')!, {
    global: { headers: { Authorization: authHeader } }
  })
  const { data: userData, error: userError } = await asUser.auth.getUser()
  if (userError || !userData?.user) return json({ error: 'Not signed in' }, 401)
  const user = userData.user

  const admin = createClient(supabaseUrl, serviceRoleKey)

  try {
    const body = (await request.json()) as Record<string, unknown>
    const action = String(body.action ?? '')

    const { data: existing } = await admin
      .from('wakatime_imports')
      .select('*')
      .eq('user_id', user.id)
      .maybeSingle()

    if (action === 'status') {
      return json({
        imported: Boolean(existing),
        summary: existing
          ? {
              days: existing.days,
              totalMs: Number(existing.total_ms),
              skippedMs: Number(existing.skipped_ms),
              cutoffDate: existing.cutoff_date,
              importedAt: new Date(existing.imported_at).getTime(),
              topLanguages: existing.top_languages ?? []
            }
          : null
      })
    }

    // One-shot, enforced here rather than on the client so a reinstall, a second
    // machine, or clearing local data can't re-import.
    if (existing) return json({ error: 'already imported' }, 409)

    const apiKey = String(body.apiKey ?? '').trim()
    if (apiKey.length === 0) return json({ error: 'Missing API key' }, 400)

    if (action === 'start') {
      // Reuse a dump that's already building or done — requesting a second one
      // just makes the user wait again for the same data.
      const current = await latestDump(apiKey)
      if (current) return json({ dumpId: current.id, percent: dumpPercent(current) })

      const created = await wakatimeFetch('/users/current/data_dumps', apiKey, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ type: 'daily', email_when_finished: false })
      })
      // 201 created, or 400 when a dump already exists — both mean "it's coming".
      if (!created.ok && created.status !== 400) {
        return json({ error: `WakaTime returned ${created.status} creating the export` }, 502)
      }
      const dump = await latestDump(apiKey)
      return json({ dumpId: dump?.id ?? null, percent: dumpPercent(dump) })
    }

    if (action === 'poll') {
      const dump = await latestDump(apiKey)
      return json({ percent: dumpPercent(dump), ready: dumpReady(dump) })
    }

    if (action === 'finish') {
      const dump = await latestDump(apiKey)
      if (!dumpReady(dump) || !dump?.download_url) {
        return json({ error: 'Export is still being prepared' }, 409)
      }

      const download = await fetch(dump.download_url)
      if (!download.ok) return json({ error: `Could not download the export (${download.status})` }, 502)
      const payload = (await download.json()) as { days?: DumpDay[]; user?: { username?: string } }

      const cutoffDate = resolveCutoff(body.firstTrackedDate, user.created_at)
      const { imported, totalMs, skippedMs, dayCount } = aggregate(payload.days ?? [], cutoffDate)
      const top = topLanguages(imported)

      // Per-language totals for the leaderboard. Only imported_ms is touched —
      // all_time_ms stays the client's business, so the growth cap still guards it.
      const perLanguage = new Map<string, number>()
      for (const day of imported) perLanguage.set(day.language, (perLanguage.get(day.language) ?? 0) + day.ms)

      for (const [language, ms] of perLanguage.entries()) {
        // Update in place when the user already has live time in this language,
        // insert otherwise. Never touches all_time_ms — that stays the client's
        // column, so the growth cap keeps guarding it untouched.
        //
        // Writing `imported_ms: ms` (not += ms) keeps this idempotent, so a retry
        // after a partial failure can't double-count.
        const { data: row, error: readError } = await admin
          .from('coding_leaderboard')
          .select('user_id')
          .eq('user_id', user.id)
          .eq('language', language)
          .maybeSingle()
        if (readError) return json({ error: `Leaderboard read failed: ${readError.message}` }, 500)

        // Never swallow these. A missing service_role GRANT fails here, and if
        // the error is ignored the import reports success while the user silently
        // gets no leaderboard credit at all.
        const { error: writeError } = row
          ? await admin
              .from('coding_leaderboard')
              .update({ imported_ms: ms })
              .eq('user_id', user.id)
              .eq('language', language)
          : await admin
              .from('coding_leaderboard')
              .insert({ user_id: user.id, language, all_time_ms: 0, imported_ms: ms })
        if (writeError) {
          return json({ error: `Leaderboard write failed for ${language}: ${writeError.message}` }, 500)
        }
      }

      const summary = {
        days: dayCount,
        totalMs,
        skippedMs,
        cutoffDate,
        importedAt: Date.now(),
        topLanguages: top
      }

      const { error: recordError } = await admin.from('wakatime_imports').insert({
        user_id: user.id,
        wakatime_user: payload.user?.username ?? null,
        cutoff_date: cutoffDate,
        total_ms: totalMs,
        skipped_ms: skippedMs,
        days: dayCount,
        top_languages: top
      })
      if (recordError) return json({ error: `Could not record the import: ${recordError.message}` }, 500)

      return json({ days: imported, summary })
    }

    return json({ error: `Unknown action '${action}'` }, 400)
  } catch (error) {
    const message = error instanceof Error ? error.message : String(error)
    const status = message === 'invalid api key' ? 401 : 500
    return json({ error: message }, status)
  }
})
