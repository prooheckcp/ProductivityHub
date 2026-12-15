# Wave C: shared brief for every screen / feature agent

Read `native/ARCHITECTURE.md` first (contract + safety rules section 7). Everything
there applies. Additions for Wave C:

## What exists (all committed, build on it, don't rewrite it)
- **core** (`native/core/include/shiba/core/`): `models.hpp`, `enums.hpp`,
  `json_models.hpp`, `stores/*.hpp` (free functions taking `Database&`, same names
  as the TS stores; they publish `events.hpp` topics after commits),
  `logic/*.hpp` (stats, details, home summary, leaderboards, recurrence,
  calendar grid, watchers, trackers), `achievements.hpp`, `recurrence.hpp`,
  `app_categories.hpp`, `time_util.hpp`, `ids.hpp`, `events.hpp`, `main_queue.hpp`.
- **platform** (`native/platform/include/shiba/platform/`): foreground app,
  app icons, notifications, secrets, login item, url scheme/single instance,
  overlay window flags, activation policy, system fonts.
- **net** (`native/net/include/shiba/net/`): http, supabase, auth_session,
  sync, leaderboard, profile, google_calendar, wakatime, heartbeat_server.
- **ui** (`native/ui/include/shiba/ui/`): `ui.hpp`, `app_context.hpp`
  (`ui::app()`: settings, `db()` for the active identity's database, `stores`,
  `user`, hooks, `drawGate`), `services.hpp` (`ui::services()`: live sessions,
  cloud clients; pointers may be null), `router.hpp` (`SHIBA_SCREEN("name", fn)`,
  `navigate`), `redraw.hpp` (`requestRedraw`, `requestRedrawIn(ms)`), `theme.hpp`,
  `draw.hpp`, `fonts.hpp`, `text.hpp`, `icons.hpp`, `i18n.hpp` (`tr`),
  `format.hpp`, `anim.hpp`, `widgets.hpp`, `theme_scenes.hpp`.
  ItemSpacing is (0,0): lay out like CSS with `ui::gap(px)` and `SameLine(0, px)`.
  Look at `native/ui/src/screens/dev_gallery.cpp` and `native/ui/src/widgets/` for
  how widgets are used.

## Rules
- **1:1 visual copy** of the Electron screen: port the `.tsx` structure and the
  `.css` values (sizes, paddings, radii, colours, font sizes/weights, hover
  states). Where exact is impossible pick the closest; list gaps in your report.
- Port behaviour from the TS feature code (hooks, contexts, modals). Keep TS names.
- Screens read data through the core stores on the UI thread (`*ui::app().db()`)
  and cache it; subscribe to the store's `core::EventBus` topic and reload on
  change (unsubscribe on shutdown or keep a static subscription). Never query
  the database every frame for big lists: cache and reload on events.
- Network calls only on worker threads; results come back via
  `core::MainQueue::post`. Render-on-demand: call `ui::requestRedrawIn(1000)` only
  while something visible ticks (running timer, clock). Never animate forever.
- Add new translation keys to every locale in `native/assets/locales/` (use the
  existing keys from the TS locale files where they exist; English text for
  missing ones is fine).
- New widgets that several screens need: put them in your own folder; if you think
  they belong in `ui/widgets/`, say so in the report instead of editing it.
- **Shared files you may NOT edit**: `ui/src/app_layout.cpp`, `ui/src/router.cpp`,
  `ui/src/ui.cpp`, `ui/include/shiba/ui/{app_context,services,router,widgets,theme}.hpp`,
  anything in `core/`, `net/`, `platform/`, `cmake/`, `CMakeLists.txt` files (unless
  your brief says so), and other agents' folders. Need a change there? Make the
  smallest local workaround and put the exact diff in your report.
- The ui library globs `ui/src/**` automatically (re-run cmake after adding files).

## Build, run, look
```sh
cd native
export CCACHE_BASEDIR="$(cd .. && pwd)"
cmake -S . -B build/<you> -DCMAKE_BUILD_TYPE=Debug
cmake --build build/<you> -j2          # -j2: eight agents share 8 GB of RAM
```
Test data: a scratch copy of the owner's real data already exists at
`/private/tmp/claude-501/shiba-core-data/userData` (do not modify it). Copy it to
your own folder first: `cp -R /private/tmp/claude-501/shiba-core-data/userData
/private/tmp/claude-501/shiba-<you>/userData`. Screenshot a route (never capture
the screen any other way):
```sh
SHIBA_HEARTBEAT_PORT=0 SHIBA_USER_DATA_DIR=/private/tmp/claude-501/shiba-<you>/userData \
SHIBA_SCREENSHOT=/private/tmp/claude-501/shiba-<you>/x.png SHIBA_ROUTE=/stats/apps \
"build/<you>/app/Shiba Track.app/Contents/MacOS/Shiba Track"
```
Look at the PNG with the Read tool. To screenshot a modal or a specific state, add
an env var your own screen reads (e.g. `SHIBA_DEBUG_STATE=timers.form`) and document it.
**Always set `SHIBA_HEARTBEAT_PORT=0`** (the owner's live app owns 51820) and
`SHIBA_USER_DATA_DIR` to your scratch copy. Never set `SHIBA_ALLOW_REAL_DATA`.

## Report (final message)
Concise: what works, screenshots you produced (paths), known gaps vs Electron,
exact diffs needed in shared files, anything left undone.
