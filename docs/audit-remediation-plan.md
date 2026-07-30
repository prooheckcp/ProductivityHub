# Remediation plan for the audit findings

Companion to [audit-findings.md](./audit-findings.md). Constraint: **fix
everything without changing functionality.** Every item below is either a pure
internal refactor or a check that rejects only input no legitimate caller
produces.

Two findings can't fully honour that constraint. They're called out explicitly in
[§7](#7-the-two-that-cant-be-purely-behaviour-preserving) rather than buried.

---

## Ordering

Phase 1 first — it's the foundation three other fixes build on, and it removes the
worst problem.

| Phase | Fixes | Why here |
| --- | --- | --- |
| 1 | P1, P4, P5 | One cache layer + O(1) appends fixes all three |
| 2 | P2 | Depends on Phase 1's change-detection primitives |
| 3 | P3, P6 | Independent, small, self-contained |
| 4 | S1, S2, S3, S5, S6 | Independent hardening; no data-shape changes |
| 5 | S4 | Needs a product decision (see §7) |

---

## How "no functionality change" gets proven

Not by inspection. Before starting, capture a golden snapshot from a **copy** of
the real data directory:

```
getStats()      × every range (1d/7d/30d/all/custom) × every category filter
getCodeStats()  × every range
getTodoStats()  × every range
getAppDetail()  × a few apps × every range
getHomeSummary()
buildBundle()
```

Serialise each result to JSON on disk. After each phase, re-run and assert
**byte-identical** output. `buildBundle()` equality is the important one — it's
what syncs and exports, so identical bundles mean identical cloud and export
behaviour.

This is worth building first; it's the only thing that makes "no functionality
change" a claim rather than a hope.

---

## Phase 1 — Storage layer (P1, P4, P5)

### 1a. Parse-once cache inside `jsonFile.ts`

Add a path-keyed cache to [`jsonFile.ts`](../src/main/store/jsonFile.ts):
`readJsonFile` populates it, `writeJsonFile` replaces the entry. Nothing else in
the codebase changes — every store module already funnels through these two
functions, so this single change removes the repeated parses behind P4.

Keying on the **resolved absolute path** handles identity switching for free:
guest and each account resolve to different paths (`dataFile()` →
`identityRoot()`), so a login/logout can't serve stale data from the previous
identity.

**Required audit before this is safe.** The cache returns the array *by
reference*, so any caller that mutates in place without writing would silently
desync the cache from disk. Every mutation site must be checked; today they all
follow `list() → mutate → writeJsonFile()` (which refreshes the entry), so they're
fine — but this must be verified per store module, not assumed. Where a caller
only reads, no copy is needed; where one mutates without writing, fix the caller.

### 1b. Append-only session files

Convert the two unbounded files — `app-usage-sessions` and `coding-sessions` — from
"one JSON array" to **JSONL, one session per line**:

- `append` → `appendFileSync(path, JSON.stringify(session) + '\n')`. O(1), no
  read, no reserialise. This is the fix for P1's 349ms stall.
- `list` → cache hit, or read once and parse per line.
- `restore` / `reset` → rewrite the file wholesale (rare: import, sync restore).

Public store APIs (`listAppUsageSessions`, `appendAppUsageSession`,
`restoreAppUsageSessions`, and the coding equivalents) keep identical signatures
and semantics, so no caller changes.

**Migration.** On first read, if the `.json` array exists and the `.jsonl` doesn't,
convert it, then rename the original to `.json.migrated` — kept, not deleted, so
the old state is recoverable. The reader must handle both formats during
rollout.

**Incidental robustness gain:** a crash mid-append can only corrupt the final
line, which the reader skips. Today a torn write is survivable only because of the
tmp-file rename; a JSONL append has less to lose.

**Also:** drop `null, 2` for these two files. Pretty-printing machine data doubles
size and serialise cost. Human-facing export in
[`exportData`](../src/main/dataTransfer.ts) keeps its formatting — that's a
separate call.

**Trade-off to accept knowingly.** This trades CPU for memory: the full history
stays in the main-process heap once loaded (~tens of MB at a year's data;
negligible at today's 3,894 sessions). It also moves the one remaining O(n) parse
to first-access. If that becomes a problem, the follow-up is **monthly shard
files** (`app-usage-sessions/2026-07.jsonl`) so a ranged query loads only the
months it overlaps — deferred, because it's a bigger change and unnecessary now.

Disk growth (~33 MB/year) is *not* addressed, deliberately: pruning or
aggregating old sessions would change what all-time and custom-range stats
report, which the constraint forbids.

### 1c. Memoise imported WakaTime intervals (P5)

Cache the result of `buildImportedIntervals` in
[`stats.ts`](../src/main/stats.ts); invalidate in `saveImportedDays` /
`clearImportedDays` / bundle restore. The data is immutable between imports, so
this is a pure win.

---

## Phase 2 — Sync (P2)

Two steps, deliberately separated: the first is safe and immediate, the second
needs a schema change.

### 2a. Move change detection into main, before the read

Today [`startPushEngine`](../src/renderer/src/sync/syncEngine.ts) pays the entire
cost — read every file, marshal the whole bundle over IPC — *and then* computes
`signature()` to decide whether to push. The expensive part happens even when
nothing changed.

Invert it: add an IPC call returning a cheap fingerprint computed in main (file
`mtime` + size per data file, plus the UTC day/week the current `signature()`
already folds in). Only when that differs from the last push does the renderer
fetch the bundle at all.

Same push decisions, same uploads, but the read-plus-IPC disappears on every
no-change tick. Raise the interval from 20s to 60s while here — the
`visibilitychange` and `beforeunload` flushes already guarantee edits aren't lost
on quit, so this doesn't weaken durability.

This alone doesn't fix the asymptotics: sessions genuinely change every minute, so
real pushes still send everything.

### 2b. Incremental session sync

The actual fix. Sessions are append-only and identified by `id`, which makes them
ideal for delta upload:

- New tables `app_usage_sessions` / `coding_sessions`, keyed `(user_id, id)`, RLS
  scoped to the owner.
- Push only rows the server doesn't have (track a high-water mark locally).
- `user_data.bundle` keeps everything else — settings, timers, tasks, notes,
  achievements — which is small and bounded.
- `pullRemote` reassembles the identical `DataBundle` from bundle + session
  tables, so `restoreBundle` and every consumer are untouched.

Behaviour is identical (same data converges to the same place); only the wire
format changes. `computeTotalTrackedMs` keeps working — it's computed from the
reassembled bundle exactly as now.

Verification: after a full sync cycle, `pullRemote()` must deep-equal the
`buildBundle()` that produced it.

---

## Phase 3 — Two contained performance fixes

### 3a. Pause the overlay while hidden (P3)

Keep `backgroundThrottling: false` — removing it reintroduces the stale-timer bug
its comment documents. Instead, stop the work:

- Main already tracks focus (`setMainFocused` in
  [`overlayWindow.ts`](../src/main/overlayWindow.ts)); broadcast the overlay's
  shown/hidden state to the overlay renderer.
- [`CornerTimers`](../src/renderer/src/features/overlay/CornerTimers.tsx) clears
  its 200ms tick and 800ms poll while hidden, and does one immediate `refresh()`
  on becoming visible.

The visible behaviour is unchanged — timers are correct and live whenever the
overlay is on screen, including the instant it appears, which is exactly what
disabling throttling was for. CPU while hidden goes to zero.

### 3b. Stream ranged responses (P6)

In [`localImageProtocol.ts`](../src/main/localImageProtocol.ts), replace
`readFileSync` + slice with `createReadStream(path, { start, end })`, converted
via `Readable.toWeb()` for the `Response` body. Identical status codes and
headers (`Content-Range`, `Accept-Ranges`, `Content-Length` from `statSync`), so
Chromium's PDF viewer behaves the same — it just stops re-reading the whole file
per range request.

---

## Phase 4 — Security hardening

### 4a. Confine the `shiba-image:` protocol (S1)

Resolve the decoded path and reject anything outside **`app.getPath('userData')`**.

The root matters: confining to the *current identity's* `getImagesDir()` /
`getAttachmentsDir()` would break images saved under a different identity (a note
written as a guest, then viewed after signing in, references the guest directory).
The userData root covers every identity and the backup directories while still
excluding `~/.ssh`, `~/Documents`, and everything else.

Every path this protocol legitimately serves is produced by `saveImage` /
`saveAttachment` / `copyImage` / `copyAttachment`, all of which write inside
userData — so nothing legitimate is rejected. Reject with 403, and log it.

### 4b. Confine the destructive path IPCs (S2)

Same helper, applied to the handlers that act on *our own* files:

- `attachments:open` → `shell.openPath` — the arbitrary-program-launch primitive
- `attachments:delete`, image delete → `unlinkSync` — the arbitrary-deletion primitive

Both only ever receive paths the app created, so confinement to the userData root
changes nothing observable.

**`attachments:copy` / `images:copy` must stay unconfined.** Their sources come
from drag-and-drop in [`NoteEditor.tsx`](../src/renderer/src/features/notes/NoteEditor.tsx)
(`file.path`), i.e. legitimately arbitrary locations on disk. Restricting them
would break dropping a file into a note. This leaves an arbitrary-file-*read*
primitive in place, which is inherent to having a "drop any file in" feature — it
is equivalent to a file picker, and the dangerous *write*, *delete* and *execute*
primitives are all closed. Documented as accepted, not overlooked.

### 4c. Reject cross-origin heartbeats (S3)

The published VS Code extension sends `Content-Type: application/json` and no
`Origin` header (verified in
[`extension.ts`](../vscode-extension/src/extension.ts)). So on `/heartbeat`:

- reject if `Origin` is present, or `Sec-Fetch-Site` is anything but `same-origin`/absent
- require `Content-Type: application/json`

A browser cannot set `Content-Type: application/json` cross-origin without a
preflight, and the server answers no preflight — so the "any website can forge
your coding time" path closes. **No extension change and no version bump**, which
matters: a shared-secret scheme would break every already-installed copy until
users updated, and that *is* a functionality change.

A token can be layered on later for defence in depth, negotiated so old
extensions keep working.

### 4d. Enable the renderer sandbox (S5)

The preload uses no Node APIs — only `ipcRenderer`, `contextBridge`,
`@electron-toolkit/preload` (itself ipcRenderer-based), and
`process.contextIsolated`, which exists in sandboxed preloads. So `sandbox: true`
should work on both windows.

Flip it, then exercise every IPC channel plus the overlay, the custom protocol
and the OAuth deep link. If `@electron-toolkit/preload` misbehaves under sandbox,
revert this one item — it's hardening, not a fix, and it's the only item here with
a real chance of not working. Restores the OS-level sandbox as the second line of
defence behind 4a/4b.

### 4e. Validate the deep link (S6)

The only URL the app ever issues is `shibatrack://auth-callback`
([`AuthContext.tsx:213`](../src/renderer/src/auth/AuthContext.tsx#L213)). Parse the
incoming URL in [`handleDeepLinkUrl`](../src/main/authProtocol.ts) and require
that host before broadcasting; drop anything else. Legitimate callbacks are
unaffected.

---

## Phase 5 — Leaderboard insert guard (S4)

See §7 — this one needs your decision before it can be written.

---

## 7. The two that can't be purely behaviour-preserving

Being direct about where the constraint doesn't hold.

### S4 — the INSERT guard genuinely cannot be free

`validate_leaderboard_update` is `before update` only, so the first INSERT for a
`(user_id, language)` pair can claim any `all_time_ms`. The obvious fix — cap
inserts by time since `auth.users.created_at` — **breaks a real, legitimate
case**: someone who used the app as a guest for a year and then signs up has a
year of genuine history and a brand-new account. Their first insert would be
rejected and their real data would never rank.

There's no server-known bound on pre-signup history. Anything the client sends
about it is exactly what's being validated. Closing this properly needs
server-side attestation of history — the same problem the WakaTime import solved
by routing through WakaTime, and there's no equivalent third party for locally
tracked time.

So the realistic options are a *mitigation*, not a fix:

1. **Generous absolute ceiling** — reject inserts above a sanity bound (e.g. 16h/day
   since account creation, plus a fixed allowance in the low thousands of hours to
   cover guest use). Blocks absurd values, passes every plausible real user, and
   the residual hole is "cheat, but only up to the allowance."
2. **Log and review** — allow the insert, record first-insert values, alert on
   outliers. Zero false positives, catches nothing automatically.
3. **Leave it.** The hole is one-shot per language (RLS grants no DELETE policy, so
   a row can't be dropped and re-inserted).

I'd suggest 1 with a deliberately loose allowance, plus 2's logging so the bound
can be tightened once there's real data. This wants your call before I write it —
option 1 can reject a legitimate user at the extreme, which is a functionality
change however unlikely.

Note this must be designed alongside [`supabase-wakatime.sql`](./supabase-wakatime.sql),
which relaxes the UPDATE path for `all_time_ms = 0` rows for the same
first-genuine-push reason.

### S2 — the copy source stays open

As described in 4b: drag-and-drop into notes means `images:copy` /
`attachments:copy` must accept arbitrary paths. The arbitrary-read primitive
therefore remains. Closing it would remove the ability to drop files into notes.

---

## Risk summary

| Fix | Risk if wrong | Caught by |
| --- | --- | --- |
| 1a cache | Stale reads if a caller mutates without writing | Golden-output diff; per-store mutation audit |
| 1b JSONL | Data loss on migration | Original kept as `.json.migrated`; bundle equality |
| 2b delta sync | Divergence between local and cloud | `pullRemote()` deep-equals `buildBundle()` |
| 3a overlay | Stale timers on reveal (the original bug) | Manual: hide/reveal repeatedly, compare to main window |
| 4a/4b confinement | A legitimate path rejected → broken image/attachment | Log rejections; open every existing note and timer image |
| 4d sandbox | Preload breaks entirely | Exercise every IPC channel; revert if needed |
| 4c heartbeat | Extension stops being tracked | Type in VS Code, confirm stats still accrue |
