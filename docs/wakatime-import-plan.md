# WakaTime history import — plan

Goal: let a user paste their WakaTime API key once, pull in the coding hours they
logged **before they started using Shiba Track**, and have those hours count both
on their own Stats page and on the public per-language leaderboard.

Two hard requirements drive the design:

1. **The UX must be one paste and one button.** No file downloads, no waiting on
   an emailed export link, no multi-step wizard.
2. **Language names must survive translation.** WakaTime's vocabulary is not ours
   and never will be — see [Language mapping](#3-language-mapping).

---

## 1. Why the WakaTime call happens on the server

The obvious build — Electron fetches WakaTime, adds up the hours, writes the
leaderboard row — cannot be trusted, because every step runs on the user's own
machine. They can patch the app, intercept the request, or skip it entirely and
call `coding_leaderboard.upsert` with the anon key. By the time Supabase sees a
number, it is self-reported.

That is already the model for live tracking: [`codeTracker.ts`](../src/main/codeTracker.ts)
listens on an unauthenticated localhost port, so anyone can `curl` fake
heartbeats at it. What actually protects the leaderboard is not client honesty —
it's the growth cap in `validate_leaderboard_update`
([`supabase-schema.sql`](./supabase-schema.sql)): `all_time_ms` may not grow by
more than `elapsed_ms × 4 + 2h` between updates. **Backfilled history is exactly
what that rule exists to reject**, so an import can never go through the normal
client path.

The fix is not OAuth. It's moving the WakaTime call into a Supabase **edge
function**. The client's only contribution is a credential that WakaTime itself
validates; the numbers are read, aggregated, and written entirely server-side
with the service role. A malicious client can withhold or corrupt its key, but it
cannot invent hours WakaTime won't confirm.

### What this does *not* protect against

- Importing a WakaTime account that isn't yours. Mitigated only by recording
  `wakatime_user` on the import row so duplicate abuse is auditable.
- A WakaTime account padded via third-party WakaTime-compatible clients.

Both are accepted. The bar is "the number came from WakaTime," not "the number
reflects reality."

---

## 2. Which WakaTime endpoint

Verified against <https://wakatime.com/developers>:

| Endpoint | Per-language? | Full history on a free plan? |
| --- | --- | --- |
| `/users/current/stats/all_time` | yes | **no** — free plans cap at ~14 days |
| `/users/current/all_time_since_today` | no, grand total only | yes |
| `/users/current/data_dumps` | yes, per day | **yes** — "summaries from account creation" |

Only the data dump satisfies both, so it is the single code path for free and
paid accounts alike. It is asynchronous:

1. `POST /users/current/data_dumps` with `{ type: 'daily' }` → job created.
2. `GET /users/current/data_dumps` → poll `status` / `percent_complete`.
3. When complete, `GET` the `download_url` → JSON with a `days[]` array, each
   entry carrying `date` and `languages[] = { name, total_seconds }`.

Dump generation takes minutes for a normal account. The UX must survive that
(see [§6](#6-ux)).

---

## 3. Language mapping

WakaTime's `/api/v1/program_languages` list and our canonical set (the values of
`EXTENSION_LANGUAGE_MAP` in [`languageExtensions.ts`](../src/shared/languageExtensions.ts))
disagree in four distinct ways. A naive string match would silently discard real
hours, so
[`supabase/functions/wakatime-import/languages.ts`](../supabase/functions/wakatime-import/languages.ts)
handles all four. It lives with the edge function rather than in `src/shared`
because the app never resolves WakaTime names itself — all WakaTime reading is
server-side.

**a. Different name for the same language.**

| WakaTime | Ours |
| --- | --- |
| `Batchfile` | `Batch` |
| `Protocol Buffer` | `Protocol Buffers` |
| `VB.NET` | `Visual Basic` |
| `Docker` | `Dockerfile` |

**b. Several WakaTime names collapsing into one of ours.**

| WakaTime | Ours |
| --- | --- |
| `Bash`, `Shell`, `ShellSession`, `ZSH`, `fish` | `Shell` |
| `SQL`, `TSQL`, `Transact-SQL`, `PLSQL`, `MySQL`, `SQLPL` | `SQL` |
| `JSON`, `JSON5`, `JSON with Comments` | `JSON` |
| `Gradle`, `Gradle Config`, `Gradle Kotlin DSL` | `Gradle` |
| `Markdown`, `RMarkdown` | `Markdown` |

**c. Dialects we fold into a parent.** WakaTime reports `JSX` and `TSX` as
first-class languages; we resolve `.jsx`/`.tsx` to `JavaScript`/`TypeScript`, so
they must fold in or a React user's history splits in half.

**d. Casing and punctuation noise.** WakaTime's own list contains true
duplicates that differ only in case — `Swig`/`SWIG`/`Swig`, `Rego`/`Rego`,
`Wikitext`/`Wikitext`, `reStructuredText`/`ReStructuredText`. So matching is done
on a normalized key (lowercase, strip everything except `a-z0-9+#` — keeping `+`
and `#` so `C++` and `C#` stay distinct) rather than the raw string.

Resolution order, in `resolveWakaTimeLanguage(name)`:

1. Explicit alias table (cases a–c), keyed normalized.
2. Our own canonical set, keyed normalized — so anything already spelled the same
   passes through with no table entry needed.
3. Otherwise `null` → the language is unmapped.

**One sync point to remember:** `CANONICAL_LANGUAGES` in that file mirrors the
values of `EXTENSION_LANGUAGE_MAP` by hand, because Deno can't import the app's
extensionless relative modules. A language added to the app but not there gets
its imported time reported as skipped rather than counted.

**Unmapped time is dropped, not silently lost.** The importer sums it and reports
it, so the UI can say "4h 30m in languages Shiba Track doesn't track was
skipped" and we can extend the alias table from real user reports instead of
guessing. This matches how live tracking already behaves — `isTrackedLanguage`
filters unknown languages out of Stats today.

### Two known gaps

- **Luau is indistinguishable.** WakaTime has no `Luau` entry, so Roblox work
  arrives as `Lua` and will be imported as `Lua`. Nothing to do about it.
- **`Dockerfile` was never tracked.** `languageForFile` returns `'Dockerfile'`
  for a file named `Dockerfile`, but `dockerfile` is not a key in
  `EXTENSION_LANGUAGE_MAP`, so `'Dockerfile'` is absent from `TRACKED_LANGUAGES`
  and `isTrackedLanguage('Dockerfile')` is `false` — meaning Dockerfile time is
  tracked live and then filtered out of every stat. Pre-existing bug, unrelated
  to this feature; fixed here with a one-line map entry since the import surfaces
  it.

---

## 4. Schema changes

The subtle part. `pushLeaderboard`
([`syncEngine.ts`](../src/renderer/src/sync/syncEngine.ts)) recomputes
`all_time_ms` from local sessions and upserts it on every sync — so anything the
edge function added to that column would be wiped on the user's next heartbeat.
Imported time therefore needs its own column that the client can never write.

```sql
alter table public.coding_leaderboard
  add column if not exists imported_ms bigint not null default 0;
```

- `validate_leaderboard_update` gains `new.imported_ms := old.imported_ms;` for
  any writer that is not the service role. Client upserts *physically cannot*
  change it, and the existing growth cap keeps guarding `all_time_ms` unchanged.
- `get_coding_leaderboard` and `get_my_coding_rank` rank on
  `all_time_ms + imported_ms` **for the `all` period only**. Daily and weekly
  stay live-only — history from 2023 is not "today."
- `get_coding_leaderboard_languages` counts `all_time_ms + imported_ms > 0`, so a
  language a user only has imported history in still appears.

### One-shot enforcement

```sql
create table public.wakatime_imports (
  user_id uuid primary key references auth.users (id) on delete cascade,
  wakatime_user text,
  cutoff_date date not null,
  total_ms bigint not null,
  skipped_ms bigint not null default 0,
  imported_at timestamptz not null default now()
);
```

Read-only to the owner, writable only by the service role. The edge function
refuses if a row exists. Server-side, so a reinstall, a second machine, or
clearing local data cannot re-import — which is exactly the "and then never
again" property.

### The cutoff

`min(client-reported first-tracked date, auth.users.created_at)`, resolved
server-side. Account creation is the only date the server knows independently.
Taking the **minimum** is what makes it safe: a lying client can only move the
cutoff *earlier* and import less, never more. Days are imported strictly
`< cutoff`, dropping the boundary day entirely — the cheap way to avoid
double-counting a day the app tracked only part of.

---

## 5. Local storage and Stats

Imported days go in a **separate** store, `imported-coding.json`, holding day
records rather than synthesized sessions:

```ts
type ImportedCodingDay = { date: string; language: string; ms: number } // date = 'YYYY-MM-DD'
```

Not folded into `coding-sessions.json`, because
[`appendCodingSession`](../src/main/store/codeSessions.ts) rewrites that entire
array every ~60s while the user types. Adding several thousand history records to
that hot path would mean rewriting megabytes per minute for no reason.

In [`getCodeStats`](../src/main/stats.ts), each day record expands into an
interval laid sequentially from that day's local midnight, so the existing range
clamping for `1d`/`7d`/`30d`/`custom` keeps working unchanged. Imported time:

- counts toward `totalMs` and `byLanguage`,
- buckets under a single `WakaTime (imported)` entry in `byProject`,
- is excluded from `byProjectFile` — the daily dump has no file-level data.

`importedCodingDays` is added to `DataBundle` so the import follows the user to
their other devices. `pushLeaderboard` reads `bundle.codingSessions` and is left
untouched, so imported time stays out of the client leaderboard path for free.

Achievements are deliberately not credited: `recordCodingUsage` fires only from
`appendCodingSession`, which the import never calls.

---

## 6. UX

One card in Settings, under "Coding tracker". Four states, never more than one
input and one button visible:

1. **Idle** — one sentence of explanation, a password-style field for the key, an
   "Import my history" button, and a "Get your API key" link that opens
   `wakatime.com/api-key` in the system browser.
2. **Working** — a progress bar driven by the dump's `percent_complete`, and the
   reassurance that matters most: *you can close this window, it'll keep going.*
3. **Done** — plain-language summary: how many hours, across how many days, up to
   what date, top languages, and the skipped-language line if any.
4. **Already imported** — the same summary, permanently, with no button.

Because the dump takes minutes, the import must survive the app closing. State
lives in `wakatime-import.json` (`status`, `dumpId`, `startedAt`), and the API
key is held in OS-encrypted storage via Electron `safeStorage` **only while the
import is pending**, then wiped. On next launch a pending import resumes polling
on its own.

Errors are translated, never raw: a rejected key becomes "That key didn't work —
check you copied the whole thing," not a 401.

The flow is renderer-driven, because `supabase-js` and the auth session live in
the renderer ([`client.ts`](../src/renderer/src/supabase/client.ts)). The
renderer invokes the edge function, then persists the returned breakdown through
IPC to main.

### Requires sign-in

Attestation needs `auth.uid()`, so guest identities can't import. Acceptable:
the leaderboard already requires an account.

---

## 7. Deploying

No CLI needed — the dashboard can do all of it, which is why the function is a
single self-contained file:

1. **SQL editor** → paste and run `docs/supabase-wakatime.sql`.
2. **Edge Functions** → *Deploy a new function* → *Via editor*, name it
   `wakatime-import`, paste `supabase/functions/wakatime-import/index.ts`.
3. Turn **off** "Verify JWT" for the function (see below), then deploy.

No secret to set: `SUPABASE_URL`, `SUPABASE_ANON_KEY` and
`SUPABASE_SERVICE_ROLE_KEY` are injected into every edge function
automatically, and the code reads the last one as its fallback.

The CLI equivalent, if preferred:

```sh
npx supabase link --project-ref bursgdyovzzdfmwkfrom
npx supabase functions deploy wakatime-import --no-verify-jwt
```

Disabling JWT verification is required, not a shortcut. The CORS preflight `OPTIONS`
request carries no `Authorization` header, so the platform's JWT gate rejects it
before the function runs — and a blocked preflight reaches the client as exactly
the same opaque *"Failed to send a request to the Edge function"* you get when the
function isn't deployed at all. Authorization isn't lost: the function calls
`getUser()` on the caller's own JWT and 401s anonymous callers.

## 8. Risk: edge function memory

A heavy user's daily dump can be tens of MB, against a Deno function limit
around 256MB. `await res.json()` should be fine, but this needs testing against a
real long-lived account. Fallback is streaming aggregation, since we only ever
need `date` + `languages[]` per day and can discard the rest as we go.

---

## 9. File-by-file

**New**
- `docs/supabase-wakatime.sql` — migration for §4 (idempotent, same style as `supabase-schema.sql`).
- `supabase/functions/wakatime-import/index.ts` — the edge function (`status` / `start` / `poll` / `finish`).
- `supabase/functions/wakatime-import/languages.ts` — alias table + `resolveWakaTimeLanguage` (§3).
- `src/main/store/importedCoding.ts` — `imported-coding.json` + import-state store.
- `src/main/wakatimeImport.ts` — persist/clear imported days, resolve local cutoff, safeStorage key handling.
- `src/renderer/src/features/settings/WakaTimeImportCard.tsx` / `.css` — the §6 card.
- `src/renderer/src/wakatime/importClient.ts` — invokes the edge function, drives polling.

**Modified**
- `src/shared/languageExtensions.ts` — add the `dockerfile` map entry (§3 gap).
- `src/shared/types.ts` — `ImportedCodingDay`, `WakaTimeImportState`, `DataBundle.importedCodingDays`.
- `src/main/stats.ts` — merge imported days into `getCodeStats` (§5).
- `src/main/dataTransfer.ts` — include/restore `importedCodingDays`.
- `src/main/ipc.ts`, `src/preload/index.ts`, `src/preload/index.d.ts` — `wakatime:*` channels.
- `src/renderer/src/pages/Settings.tsx` — mount the card.
- `src/renderer/src/features/stats/CodeStatsPanel.tsx` — note when imported time is in range.
