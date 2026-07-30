# Audit: memory, performance, and security findings

Scope: whole project (main process, preload, renderer, Supabase schema). Dated
2026-07-29. Severities are about *this* app's threat model — a local desktop
tracker with a public leaderboard — not generic CVSS.

Measurements were taken against the real data directory
(`~/Library/Application Support/productivityhub/data`), roughly 10 days of use.

---

## Summary

| # | Finding | Severity |
| --- | --- | --- |
| [P1](#p1) | Every session append rewrites the entire history file, synchronously, on the main process | **Critical** |
| [P2](#p2) | The full dataset is re-uploaded to Supabase every 20 seconds | **Critical** |
| [P3](#p3) | Overlay window runs unthrottled forever, including while hidden | High |
| [S1](#s1) | `shiba-image:` protocol will read any absolute path on disk | High (contingent) |
| [P4](#p4) | Home/Stats re-parse the whole session history on a timer | Medium |
| [P6](#p6) | Range requests read the entire file into memory each time | Medium |
| [S2](#s2) | IPC handlers accept arbitrary filesystem paths (open / delete / copy) | Medium (contingent) |
| [S3](#s3) | Code-tracker HTTP endpoint accepts unauthenticated cross-origin writes | Medium |
| [S4](#s4) | Leaderboard anti-cheat has no INSERT guard | Medium |
| [P5](#p5) | Imported-history intervals rebuilt on every stats query | Low–Medium |
| [S5](#s5) | `sandbox: false` on both windows | Informational |
| [S6](#s6) | Deep-link URL forwarded to the renderer unvalidated | Low |

The root cause behind P1, P2 and P4 is the same: **there is no retention or
aggregation policy anywhere**. Every session ever recorded is kept as an
individual object in a single JSON array that is read and rewritten in full.

---

## Performance and memory

### P1 — Every append rewrites the whole history file, synchronously, on the main process {#p1}

**Severity: Critical.** [`appendAppUsageSession`](../src/main/store/appUsage.ts)
and [`appendCodingSession`](../src/main/store/codeSessions.ts) both do
`list() → push() → writeJsonFile()`. That reads, `JSON.parse`s, re-serializes and
rewrites the *entire* history on every single append — with `readFileSync` /
`writeFileSync`, on the main process, where it blocks all IPC.

Measured today:

```
app-usage-sessions.json   948,692 bytes   3,894 sessions   (~10 days)
                          ~93 KB/day  =>  ~33 MB/year
parse 2.5ms + stringify 2.4ms           =>  ~4.9ms per append
```

Projected at one year of the same usage (140k sessions, 33 MB):

```
parse 132ms + stringify 217ms           =>  ~349ms blocking, per append
```

[`appTracker`](../src/main/appTracker.ts) appends at least once a minute
(`CHECKPOINT_MS = 60_000`) and again on every app switch, so within a year the
main process stalls for a third of a second at least once a minute, permanently.
Blocked IPC means visible UI freezes and dropped heartbeats from the extension.

Contributing detail: `writeJsonFile` uses `JSON.stringify(data, null, 2)`.
Pretty-printing machine-read data roughly doubles both file size and serialize
cost for no benefit.

**Fix.** Stop rewriting whole files. In rough order of effort: append-only JSONL
(an append is then O(1) regardless of history size); or SQLite; or, keeping the
current shape, roll sessions older than ~7 days into per-day/per-app totals and
prune. Drop the `null, 2` for these files either way.

### P2 — The full dataset is re-uploaded to Supabase every 20 seconds {#p2}

**Severity: Critical.** [`startPushEngine`](../src/renderer/src/sync/syncEngine.ts)
runs `flush()` on a 20s interval. Each flush calls `window.api.data.getBundle()`
→ [`buildBundle`](../src/main/dataTransfer.ts), which reads *every* data file,
marshals the whole thing across IPC into the renderer, and then `pushRemote`
writes all of it into a single Supabase JSONB column.

The `signature()` guard doesn't help: app-usage grows at least once a minute, so
the signature changes and a full push happens.

- Today (~1 MB bundle): ~1 MB every push → on the order of **60 MB/hour uploaded**.
- At one year (~33 MB bundle): ~**2 GB/hour**, all of it rewriting one Postgres
  row, plus 33 MB crossing IPC and being held as JS objects in the renderer each
  time (GC pressure and peak-memory spikes).

Each flush additionally re-iterates every session in `pushLeaderboard` *and*
`pushAppLeaderboard`.

**Fix.** Sync incrementally — push only collections that changed, and send
sessions as deltas since the last push rather than the entire history. Fixing P1
by aggregating old sessions shrinks this proportionally.

### P3 — Overlay window runs unthrottled forever, including while hidden {#p3}

**Severity: High** (battery/CPU, not correctness).
[`overlayWindow.ts`](../src/main/overlayWindow.ts) sets
`backgroundThrottling: false`, and the overlay is hidden whenever the main window
is focused — i.e. most of the time. Meanwhile
[`CornerTimers`](../src/renderer/src/features/overlay/CornerTimers.tsx) keeps two
intervals running permanently:

```
TICK_MS = 200   =>  ~5 React re-renders/second
POLL_MS = 800   =>  ~1.25 IPC round-trips/second, each re-reading timers.json
```

That continues while the window is invisible, forever, on battery.

The comment explains why throttling was disabled (a throttled hidden window
showed stale timers when revealed), which is a real problem — but the fix
disabled throttling globally instead of pausing the work. Main already tracks
focus (`setMainFocused`); it can push a visibility event so the overlay stops
polling while hidden and refreshes once on reveal.

### P4 — Home and Stats re-parse the whole session history on a timer {#p4}

**Severity: Medium**, and scales directly with P1.

- [`Home.tsx`](../src/renderer/src/pages/Home.tsx) polls `getHomeSummary` every
  30s. [`homeSummary`](../src/main/homeSummary.ts) calls
  `listAppUsageSessions()` (a full parse) and also calls `listTasks()` twice,
  `listTimers()` twice, and `listProjects()`/`listCategories()` inside a lookup —
  each one a fresh `readFileSync` + `JSON.parse`.
- [`getStats`](../src/main/stats.ts) parses the sessions once but then runs
  `sumByKey` twice and `attachCategories` twice across all apps.

Eventually this is a 33 MB parse every 30 seconds. Caching parsed stores in
memory with invalidation on write would remove most of it.

### P5 — Imported-history intervals are rebuilt on every stats query {#p5}

**Severity: Low–Medium.** Mine, introduced with the WakaTime import.
`buildImportedIntervals` in [`stats.ts`](../src/main/stats.ts) expands every
imported `(day, language)` record into interval objects on *every* `getCodeStats`
call — roughly 10k allocations per call for a 5-year history, discarded
immediately. The imported data is immutable after import, so it should be built
once and memoized (invalidated on import/clear).

### P6 — Range requests read the entire file into memory {#p6}

**Severity: Medium.** [`localImageProtocol.ts`](../src/main/localImageProtocol.ts)
does `readFileSync(absolutePath)` for the whole file and *then* slices out the
requested byte range for a 206 response. Chromium's PDF viewer issues many Range
requests per document, so a 50 MB attachment is fully re-read into memory for
each one.

**Fix.** `createReadStream(path, { start, end })` for ranged requests.

---

## Security

Two of these (S1, S2) require code execution in the renderer to exploit. That
bar is currently high — CSP is genuinely tight (`default-src 'self';
script-src 'self'`), and `react-markdown` is used **without** `rehype-raw`, so
user-authored notes can't inject HTML or script. They're listed because they are
defence-in-depth failures: each one converts any future renderer XSS directly
into full file disclosure, and notes/attachments sync to the cloud.

### S1 — `shiba-image:` protocol will read any absolute path {#s1}

**Severity: High (contingent).** In
[`localImageProtocol.ts`](../src/main/localImageProtocol.ts):

```ts
const absolutePath = decodeURIComponent(url.pathname)
// ...
const file = readFileSync(absolutePath)
```

No confinement to the images/attachments directories, and the scheme is
registered with `corsEnabled: true, supportFetchAPI: true`. Anything running in
the renderer can read any file the user can:

```js
await fetch('shiba-image:///Users/you/.ssh/id_rsa').then(r => r.text())
```

**Fix.** `resolve()` the path and reject anything not inside `getImagesDir()` or
`getAttachmentsDir()`.

### S2 — IPC handlers accept arbitrary filesystem paths {#s2}

**Severity: Medium (contingent).** All unvalidated, in [`ipc.ts`](../src/main/ipc.ts):

| Channel | Primitive granted |
| --- | --- |
| `attachments:open` → `shell.openPath(path)` | launch **any** file via its OS handler — i.e. arbitrary program execution |
| `attachments:delete`, image delete → `unlinkSync` | delete **any** file |
| `attachments:copy`, `images:copy` → `copyFileSync(src, …)` | read **any** file into a directory that syncs to the cloud |

**Fix.** Same as S1 — confine every path argument to the app's own directories
before acting on it.

### S3 — Code-tracker HTTP endpoint accepts unauthenticated cross-origin writes {#s3}

**Severity: Medium.** [`codeTracker.ts`](../src/main/codeTracker.ts) gets the
important parts right — it binds `127.0.0.1` only and caps the body at 1 MB — but
`POST /heartbeat` has no shared secret, no `Origin` check, and no `Content-Type`
check.

Any website the user visits can therefore post fake heartbeats: a cross-origin
`POST` with `Content-Type: text/plain` is a "simple request" needing no
preflight, and the handler parses the body itself so the content type is
irrelevant. Any other local process can do the same.

Impact is fabricated coding time — inflated local stats and a leaderboard rank.
Reads are *not* exposed: no CORS headers are sent, so a page can't read
`/stats/last24h` back.

**Fix.** Have the app generate a token, pass it to the VS Code extension, and
require it on `/heartbeat`; additionally reject requests carrying a
cross-site `Origin` / `Sec-Fetch-Site`.

### S4 — Leaderboard anti-cheat has no INSERT guard {#s4}

**Severity: Medium.** In [`supabase-schema.sql`](./supabase-schema.sql),
`validate_leaderboard_update` is a `before update` trigger only. The first
`INSERT` for a given `(user_id, language)` is therefore completely unchecked — a
client can claim any `all_time_ms` on its first write for a language it has never
pushed before. Same for `app_leaderboard`.

Note this interacts with [`supabase-wakatime.sql`](./supabase-wakatime.sql),
which deliberately relaxes the UPDATE path when `old.all_time_ms = 0` (needed so
an import-created row doesn't break the user's first genuine push). Both should be
addressed together, with a plausibility ceiling applied on insert as well —
e.g. bounded by time since account creation.

### S5 — `sandbox: false` on both windows {#s5}

**Informational.** Set in both [`index.ts`](../src/main/index.ts) and
[`overlayWindow.ts`](../src/main/overlayWindow.ts). `contextIsolation` defaults to
on and `nodeIntegration` to off in Electron 41, so the renderer has no direct Node
access and this is not itself a vulnerability. It's listed because it removes the
OS-level sandbox as a second line of defence, which is exactly what makes S1 and
S2 worth fixing rather than shrugging at.

### S6 — Deep-link URL forwarded to the renderer unvalidated {#s6}

**Severity: Low.** [`handleDeepLinkUrl`](../src/main/authProtocol.ts) checks only
the `shibatrack://` scheme prefix before broadcasting the whole URL to the
renderer's auth handler. Any local app or web page can invoke the scheme. PKCE
makes session injection impractical (the `code_verifier` is local), so this is
minor — but the host/path should be validated against the expected callback shape
before the URL is handed to the auth code path.

---

## Not problems

Checked and found sound, recorded so they don't get re-audited:

- `writeJsonFile` writes to a `.tmp` file and `renameSync`s — crash-safe against
  torn writes.
- `saveAttachment` / `saveImage` name files with `randomUUID()` and a
  regex-validated extension, so no traversal on the write path.
- `icnsToPngDataUrl` cleans its temp directory in a `finally`.
- `startPushEngine`, and every renderer `useEffect` interval/listener reviewed
  (`Modal`, `IconSelect`, `UserChip`, `TaskStatusControl`, `NoteEditor`,
  `useTimers`, `useClock`, `useTodo`, `CornerTimers`, `ThemeContext`) return
  matching cleanups; `addEventListener`/`removeEventListener` counts balance in
  all five animated themes, each of which also cancels its rAF loop.
- `setWindowOpenHandler` denies new windows and routes to `shell.openExternal`.
- CSP present on both `index.html` and `overlay.html`; `webSecurity` not disabled.
- The Supabase anon key in the build is public by design, and `.env` is gitignored.
