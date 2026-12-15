# Shiba Track: C++ + Dear ImGui rewrite plan

Status: owner decisions recorded 2026-12-08 (section 9). Branch: `DearGuiRewrite`, cut from `fix/sync-disk-io`, so the TypeScript code here is the reference behaviour, including the sync pacing and auth fixes from PR #1.

The rewrite is carried out by Claude in working sessions, with the owner checking what Claude cannot (section 7).

## 1. Goal

Replace the Electron + React + TypeScript app with a native C++ app that uses Dear ImGui for its interface, on macOS, Windows and Linux, keeping every feature and all existing user data. When the port is done, the Electron code is deleted.

The rewrite is done when the native app can replace the installed Electron app on a machine with existing data, with nothing missing from the parity list in section 4 (apart from recorded deviations, section 3.10) and the budgets below met.

### Budgets

Baseline measured on the installed Electron build (macOS, Apple Silicon, 16.9 MB of app-usage history, window mostly hidden):

| | Electron today | Native target |
|---|---|---|
| Memory, hidden in tray | 210–250 MB, spikes to 485 MB | under 40 MB, no spikes |
| Memory, window open | about 250 MB | under 90 MB |
| CPU, hidden in tray | 0.6–6% | under 0.1% |
| Recording one app switch | about 235 ms (rewrites a 17 MB file) | under 2 ms |
| Cold start to first frame | 1–2 s | under 300 ms |
| Installed size | 323 MB | under 40 MB, PDF renderer included |

These are checked at the end of each phase that can affect them, not only at the end.

### Not goals

- No new features during the rewrite.
- No change to the Supabase schema, the `wakatime-import` edge function, or the VS Code extension. The native app speaks to all three exactly as the Electron app does.
- No redesign. The target is a 1:1 visual copy.

## 2. What exists today

About 42,000 lines: 24,000 of React (TSX), 9,100 of CSS, 5,600 of main-process TypeScript, 2,000 of shared logic, plus the VS Code extension and one edge function.

| Area | Where | Size | Notes for the port |
|---|---|---|---|
| Shared logic | `src/shared/` | 2,046 | Time math, recurrence, calendar recurrence (RRULE), achievements, language and app catalogs, sync bundle. Pure functions: port first, with tests. |
| Storage | `src/main/store/` | 1,900 | One JSON file per collection, fully rewritten on every change. Identity in `auth.json` selects the data folder (guest or `accounts/<userId>/`). |
| Trackers and watchers | `src/main/*.ts` | 1,000 | App tracker (`osascript` every 5 s on macOS, PowerShell on Windows, nothing on Linux), code tracker (local HTTP server on port 51820 for the VS Code extension), alarms, deadlines, recurring tasks, calendar reminders. |
| Stats | `src/main/stats.ts` and detail files | 700 | Aggregations over sessions for charts and detail panels. |
| Google Calendar | `src/main/googleCalendar.ts` | 730 | OAuth for installed apps (PKCE, loopback redirect), two-way sync, tokens encrypted with Electron `safeStorage`. |
| Window shell | `src/main/index.ts`, `overlayWindow.ts`, `tray.ts`, `loginItem.ts`, `authProtocol.ts` | 550 | Main window, tray, hide-to-tray, launch at login, `shibatrack://` links, and a transparent, click-through, always-on-top overlay window for pinned timers. |
| IPC | `src/main/ipc.ts`, `src/preload/` | 1,036 | 102 channels. These disappear: the interface calls the core library directly. |
| Calendar screens | `features/calendar/`, `pages/Calendar.tsx` | 2,360 + 1,360 CSS | Month, time-grid and agenda views, drag to move and resize, event form, Google modal. The largest screen. |
| Notes | `features/notes/` | 1,602 + 1,038 CSS | Block editor: markdown, table, image, PDF, audio, freehand drawing. Groups, colours, ordering. |
| To-do | `features/todo/` | 1,491 + 1,239 CSS | Projects, categories, sprints, priorities, subtasks, statuses, recurrence, markdown descriptions, image gallery. |
| Stats screens | `features/stats/` | 1,022 | Two bar charts and two pie charts (Recharts), detail modals, app icons, language icons. |
| Timers, clock, overlay | `features/timers/`, `clock/`, `overlay/` | 1,470 | Timers, alarms, countdowns, pinned timers in screen corners. |
| Accounts | `auth/`, `sync/`, `leaderboard/`, `onboarding/`, `wakatime/` | 2,039 | Supabase email and OAuth sign-in, profile and onboarding, paced cloud backup, two leaderboards with country and language filters, avatar upload, WakaTime import. |
| Settings and themes | `features/settings/`, `theme/` | 954 + 8,032 | 12 colour themes, 15 animated themes (14 are canvas scenes, several are playable mini-games such as Pac-Man), 6 font choices, text colour. Some themes unlock through achievements. |
| Translations | `i18n/locales/` | 5 files | English, Spanish, Japanese, Portuguese, Chinese. Coverage is partial: many strings are still hard-coded English. |

## 3. Decisions

**3.1 Side-by-side build, one cutover, then Electron is deleted.** The native app lives in `native/` in this repo. The Electron app receives no further changes; it stays installed only as the fallback until the native app passes the parity list. At cutover, `src/`, `electron.vite.config.ts`, the Electron dependencies and the Electron build scripts are removed. The two apps never run at once on one machine: both bind port 51820 and both would record app usage.

**3.2 Layers.** Four static libraries and one executable:

```
native/
  core/       models, stores, stats, recurrence, achievements, sync bundle. No UI, no OS calls.
  platform/   one implementation per OS behind a small interface (see 3.5)
  net/        HTTP client, Supabase client, Google Calendar client, heartbeat server
  ui/         Dear ImGui screens, widgets, theme, fonts, translations
  app/        main(), event loop, wiring
  tests/      unit tests and golden parity tests
```

`core` must build and pass its tests with no window system present. That keeps the logic testable and stops interface code from reaching into storage.

**3.3 Storage: SQLite, with a one-time import. (Decided.)** Sessions (app usage, coding, timer) become append-only tables with an index on start time; the rest become ordinary tables. On first run the native app imports the existing JSON files for every identity folder, verifies row counts and total tracked time against the source, and leaves the JSON files untouched as the backup. The export/import bundle (`DataBundle` JSON) keeps its format, because `user_data.bundle` in Supabase and existing export files use it.

**3.4 Window and rendering: SDL3 with its GPU or renderer backend, Dear ImGui 1.92 or later.** SDL3 covers windows, input, text input with IME, a tray API, transparent and always-on-top windows on all three systems. ImGui 1.92 loads font glyphs on demand, which is what makes Japanese and Chinese text practical. GLFW + OpenGL is the fallback if a spike fails on SDL3.

**3.5 All three platforms ship at cutover. (Decided.)** Everything OS-specific sits behind one header so the rest of the code has no `#ifdef`, and all three implementations are written in the same phase:

| Capability | macOS | Windows | Linux |
|---|---|---|---|
| Foreground app changes | `NSWorkspace` activation notifications (event-driven, no polling) | `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)` | X11 `_NET_ACTIVE_WINDOW`; Wayland has no general API. The Electron app tracks nothing on Linux, so X11 support is a gain and Wayland stays unsupported |
| App icons | `NSWorkspace iconForFile` | `SHGetFileInfo` | desktop entry lookup |
| Notifications | `UNUserNotificationCenter` | WinRT toast | libnotify |
| Secret storage | Keychain | DPAPI / Credential Manager | libsecret |
| Launch at login | `SMAppService` | Run registry key | autostart desktop file |
| `shibatrack://` links | `CFBundleURLTypes` in `Info.plist` plus Apple Event handler | registry scheme plus single-instance pipe | desktop file `MimeType` |
| Click-through overlay | `NSWindow.ignoresMouseEvents`, all-spaces collection behaviour | `WS_EX_LAYERED \| WS_EX_TRANSPARENT` | X11 input shape |
| Tray | SDL3 tray API, native fallback | same | same |

The Electron build never declared the URL scheme in `Info.plist`; the native bundle must.

CI builds and runs the tests on all three systems from Phase 1, so cross-platform breakage shows up the day it is written. CI cannot check tray, overlay, notifications or foreground tracking; those need a person at a Windows and a Linux machine (section 7).

**3.6 Draw only when something changed.** Dear ImGui redraws every frame by default, which would use more CPU than Electron does at rest. The event loop blocks in `SDL_WaitEventTimeout` and renders only on input, on a data-change signal from a worker thread, or on a timer tick (once a second while a running timer is on screen, 60 fps only while an animated theme is visible and the window is focused). When the window is hidden to the tray, nothing renders and the GPU context can be released. All file, database and network work happens on worker threads; the interface thread reads immutable snapshots.

**3.7 Libraries.**

| Need | Choice |
|---|---|
| Build | CMake, dependencies pinned with vcpkg manifest mode |
| JSON | nlohmann/json for the bundle; simdjson only if import time needs it |
| Database | SQLite (amalgamation) |
| HTTP client | libcurl |
| Local HTTP server (heartbeats, Google loopback redirect) | cpp-httplib |
| Charts | ImPlot |
| Markdown rendering | md4c with an ImGui renderer (imgui_md as the starting point) |
| PDF rendering (note PDF blocks, decided) | PDFium prebuilt binaries: pages rasterised to textures, scroll and zoom in the note |
| Images | stb_image; platform decoders for HEIC and similar |
| Audio playback (note audio blocks, alarm sounds) | miniaudio |
| Fonts | FreeType through ImGui; system fonts for CJK to keep the download small |
| Tests | doctest or Catch2 |

**3.8 Accounts.** There is no official Supabase C++ client. `net/` implements the small part the app uses: GoTrue (`/token` for password and refresh, `/signup`, `/authorize` with PKCE, `/logout`), PostgREST calls for `profiles`, `user_data`, both leaderboard tables and `app_icons`, eight RPCs, and Storage for `avatars`. Rules carried over from the Electron fixes:

- The session lives in the OS secret store.
- A refresh that fails for a temporary reason (offline, 5xx, Cloudflare 52x) keeps the session and retries each minute. It never changes the data folder.
- A session the server rejects shows the sign-in screen but keeps the account's data folder. Only an explicit sign-out switches to guest.
- Cloud pacing: full snapshot at most every 6 hours and only when changed; leaderboard rows every 5 minutes and only changed rows.

Two things cannot be carried over, and users do them once after the switch: sign in again (the Electron session is in Chromium storage), and reconnect Google Calendar (its tokens are encrypted with an Electron-specific key).

**3.9 Identity and data location.** Keep bundle id `com.shibatracker.app`, the user-data folder name `productivityhub`, the `auth.json` format and the `accounts/<userId>/` layout, so the native app finds existing data without asking.

**3.10 Visual fidelity: 1:1, closest match where that is impossible. (Decided.)** Each screen is built against screenshots of the Electron app at the same window size, in the default theme and one dark theme. Sizes, spacing, radii and colours come from the CSS values, not from eyeballing. Effects with no direct ImGui equivalent (soft shadows, blur, CSS transitions) get the closest drawn substitute: layered translucent rectangles for shadows, short eased animations driven by the frame timer. Anything that still differs is written to `docs/native-deviations.md` with a before/after screenshot, so the differences are a known list instead of a surprise.

**3.11 Animated themes: port all 15; drop any that proves too hard. (Decided.)** The 14 canvas scenes map closely onto `ImDrawList` calls. A theme is dropped only after an attempt, and the drop is recorded in the deviations file. If a dropped theme was an achievement reward, the achievement stays and its reward text is updated.

## 4. Parity list

The native app must do all of this before cutover. Each line is ticked off in this file as its phase lands.

- **Tracking:** foreground-app sessions with 60 s checkpoints and 1 s minimum; coding sessions from VS Code heartbeats on port 51820 with the same idle timeout (5 min), gap cap (60 s) and the same three endpoints (`POST /heartbeat`, `GET /ping`, `GET /stats/last24h`); app category detection; app icons.
- **Timers:** create, edit, run, stop; sessions; pinned timers in the overlay window; timer-to-task links.
- **To-do:** projects, categories, sprints, priorities, statuses, subtasks, recurrence, deadlines with notifications, markdown descriptions, images.
- **Stats:** timers, apps, code and to-do panels; custom date ranges; detail panels per app, language, timer and project.
- **Calendar:** month, week/day time grid, agenda; create, edit, drag, resize; recurrence; reminders; Google Calendar connect, two-way sync and background sync.
- **Notes:** groups, ordering, colours; markdown, table, image, PDF (rendered in place), audio and drawing blocks; attachments.
- **Clock:** alarms, countdown timers, alarm notifications while hidden.
- **Home, achievements:** summary screen; all achievements and unlock popups.
- **Accounts:** email sign-up and sign-in, Google and GitHub sign-in through `shibatrack://`, onboarding, profile with username, country and avatar, both leaderboards, cloud backup and restore onto a fresh machine, guest-data adoption prompt, WakaTime import.
- **Settings:** 12 colour themes, 15 animated themes, achievement-locked themes, 6 fonts, text colour, 5 languages, launch at login, overlay toggle, data export and import.
- **Shell:** tray, hide to tray, single instance, launch hidden at login, notifications.

## 5. Phases

No calendar estimates. Writing the code is not the limit; the pace is set by session token limits and by the checks in section 7 that need the owner. Sizes are relative (S, M, L, XL) and each phase ends in something that builds and runs, so work can stop and resume at any phase boundary. `docs/native-progress.md` records what is done, what is in flight and what is blocked, so a new session can pick up without re-reading everything.

### Phase 0: Skeleton and risk checks (S)

The real project skeleton (CMake, vcpkg manifest, CI on three systems, empty libraries), plus four checks built inside it instead of as throwaway code:

1. **Idle cost.** Window, tray, hide-to-tray, event-driven loop. Pass: under 0.1% CPU and under 40 MB when hidden.
2. **Overlay.** Transparent, click-through, always-on-top window on every macOS space, with one clickable region.
3. **Text.** Japanese and Chinese rendering from system fonts with on-demand glyphs, and typing through the system IME.
4. **Look.** The Time Tracker screen with static data, compared with a screenshot of the Electron app.

A failed check changes the approach for that item (for example GLFW instead of SDL3, or a native overlay window); it does not stop the project.

### Phase 1: Core library and storage (M)

- Models for everything in `src/shared/types.ts`.
- SQLite schema, migrations table, JSON importer with verification, bundle export and import.
- Ports of time math, recurrence, calendar recurrence, achievements, catalogs, stats and detail aggregations, leaderboard aggregation, home summary.
- Identity handling (`auth.json`, per-identity data folder).

Exit: golden tests pass (section 6); importing a copy of real data reproduces the Electron app's stats output exactly; appending a session takes under 2 ms with 100,000 sessions stored.

### Phase 2: Background engine and platform layers (M)

- Platform layer for macOS, Windows and Linux: foreground-app events, icons, notifications, secret storage, login item, URL scheme, tray.
- Code tracker HTTP server, byte-compatible with the published VS Code extension.
- Watchers: alarms, deadlines, recurring tasks, timer-task links, calendar reminders.

Exit: runs headless on macOS against a copy of real data with the Electron app closed and records sessions correctly; "hidden in tray" budgets met; Windows and Linux layers compile and pass tests in CI (their runtime behaviour is checked in Phase 7).

### Phase 3: Interface foundation (M)

- Event loop from 3.6, worker threads, snapshot model.
- Widget kit matching `components/`: button, card, modal, confirm dialog, page header, progress bar, icon select, empty state, sidebar, user chip, toasts.
- Theme tokens (gradient, card tint, contrast, text colour), the 12 colour themes, 6 font choices mapped to system fonts.
- Translation tables built from the existing locale files; hard-coded English strings move into them as screens are ported.
- Icon set converted from `components/icons.tsx` (SVG paths) to a font or baked textures.

Exit: sidebar navigation between empty screens, theme switching, language switching, window budgets met.

### Phase 4: Screens (XL)

Screens are independent once Phase 3 exists, so several can be written in parallel. Order of merging, smallest and most-used first:

1. Time Tracker and the timer overlay window
2. Stats (ImPlot charts, detail panels)
3. To-do (projects, tasks, modals, markdown field)
4. Clock
5. Home and Achievements
6. Settings (without animated themes)
7. Notes (block editor, PDFium viewer)
8. Calendar (custom month and time-grid widgets, drag and resize)

Exit: every local feature in section 4 works offline in guest mode; each screen compared with its Electron screenshot.

### Phase 5: Accounts and cloud (L)

- Supabase client and the session rules from 3.8; sign-in screen, onboarding, profile, avatars.
- Paced sync engine, restore onto a fresh machine, guest-data adoption.
- Leaderboards, app-icon contribution, WakaTime import.
- Google Calendar OAuth and sync.

Exit: a fresh machine can sign in and restore; an existing machine keeps its local data as the source of truth; a simulated outage (blocked network, forced 522) never changes the data folder; database writes per hour stay within the pacing rules.

### Phase 6: Animated themes (L)

Port the 14 canvas scenes to `ImDrawList` and the Doge decoration to textured quads, under rule 3.11. They are self-contained and can be written in parallel. Frame rate capped at 60, paused when the window is unfocused or hidden.

Exit: every theme present or recorded as dropped; unlock rules intact; CPU returns to idle within a second of hiding the window.

### Phase 7: Packaging and cutover (M)

- macOS `.app` with a complete `Info.plist`, ad-hoc signing as today, DMG. Windows NSIS installer. Linux AppImage and `.deb`.
- Runtime check of the Windows and Linux builds by the owner (section 7).
- Upgrade path: the first native launch imports existing data and shows a one-time note about signing in again and reconnecting Google Calendar.
- Install the native build on the owner's Mac in place of the Electron app.
- Delete the Electron code (3.1), update `README.md`, and remove the golden-test generator, which depends on the TypeScript sources; its generated fixtures stay.

## 6. Testing

The TypeScript app has no automated tests, so "same behaviour" has to be made checkable.

- **Golden tests.** A script in `scripts/` runs the existing TypeScript functions (time math, recurrence, RRULE generation, stats, achievements, leaderboard aggregation, ISO week keys, total tracked time) over fixture data and writes expected JSON. The C++ tests load the same fixtures and must produce identical output.
- **Real-data check.** A command-line tool in `native/` imports a copy of a real data folder and prints stats for fixed date ranges; compare with the Electron app's output for the same ranges.
- **Protocol tests.** Heartbeat server tested with recorded requests from the VS Code extension. Supabase and Google clients tested against recorded responses, including 401, 5xx and 522.
- **Budget checks.** A script that launches the app, hides it, and samples memory and CPU for a minute, failing if a budget is exceeded.
- **Screenshot comparison** per screen against the Electron app (3.10).

## 7. Who checks what

Claude can check alone: that all three platforms compile, unit and golden tests, the real-data check, protocol tests, memory and CPU budgets on macOS, the headless engine on macOS.

The owner has to check, because it needs eyes, accounts or other machines:

| Check | When |
|---|---|
| Each screen looks right next to the Electron app | Phase 0 (one screen), then per screen in Phase 4 |
| Typing Japanese or Chinese through the IME | Phase 0 |
| Google and GitHub sign-in, Google Calendar connect (needs the owner's accounts and a working Supabase Auth) | Phase 5 |
| Tray, overlay, notifications, foreground tracking, installer on a real Windows machine | Phase 7 |
| The same on a real Linux machine (X11) | Phase 7 |
| A few days of normal use on the native build before the Electron code is deleted | Phase 7 |

If screen recording permission is granted to the terminal, Claude can take and compare the screenshots itself and the first row shrinks to a final sign-off.

## 8. Risks

| Risk | Why it matters | Handling |
|---|---|---|
| Idle redraw | Default ImGui usage would be worse than Electron on battery | Decision 3.6; budget check from Phase 0 onward |
| CJK text and IME | Two of five languages; ImGui's weak spot historically | Phase 0 check 3 |
| Visual fidelity | 9,100 lines of CSS: shadows, blur, transitions and flexible layout have no direct equivalent | Decision 3.10; deviations file |
| Calendar and notes editors | Rich interaction built on browser features (drag, rich editing, PDF and audio elements) | Ported last among screens; PDFium for PDFs |
| Windows and Linux untested until late | Claude works on a Mac; CI proves they compile, not that they behave | Platform code kept small behind one interface; owner check in Phase 7 |
| Text editing quality | No spellcheck, limited selection in rendered markdown, simpler multi-line editing | Recorded in the deviations file; markdown edits use a plain text field with preview |
| Hand-written auth | Security-sensitive code with no library behind it | Minimal surface, tokens only in the secret store, tests for every refresh outcome |
| Unsigned binaries | Windows SmartScreen and macOS Gatekeeper warn on unsigned apps, as they do for the Electron build today | Same ad-hoc signing as now; proper signing is out of scope |

## 9. Owner decisions (2026-12-08)

1. **Platforms:** macOS, Windows and Linux all ship at cutover.
2. **Storage:** SQLite.
3. **Fidelity:** 1:1 visual copy; closest possible where exact is not possible.
4. **Animated themes:** port them; any that is too hard is dropped from the new version.
5. **PDF blocks:** embed a PDF renderer.
6. **Screen readers:** not wanted. The native app has no screen-reader support, and none is planned.
7. **Electron:** no further work; deleted once the port is done.

Still open:

- Are a Windows machine and a Linux machine (X11) available for the Phase 7 checks? Without them those two builds ship compiled but unverified.
