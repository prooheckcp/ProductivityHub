# Native Shiba Track: architecture and working rules

Read this before writing code in `native/`. The plan it implements is
`docs/dear-imgui-rewrite-plan.md`; progress is tracked in `native/PROGRESS.md`.

The TypeScript app in `src/` is the **reference behaviour**. When in doubt about
what something should do, read the TypeScript and do the same thing.

## 1. Modules and dependency direction

```
core      <- platform <-+
core      <- net      <-+- ui <- app
```

| Module | Namespace | Owns | May use |
|---|---|---|---|
| `core/` | `shiba::core` (models in `shiba`) | data model, SQLite storage, stores, pure logic (time, recurrence, stats, achievements, catalogs, tracker state machines), event bus, main-thread queue | C++ standard library, SQLite, nlohmann/json. **No OS calls, no UI, no networking.** File I/O only inside storage/import code. |
| `platform/` | `shiba::platform` | everything OS-specific: foreground app, icons, notifications, secrets, login item, URL scheme, tray, overlay window flags, file dialogs, open URL, system language | core |
| `net/` | `shiba::net` | HTTP client (libcurl), Supabase client, Google Calendar client and sync, WakaTime import client, local heartbeat server (cpp-httplib) | core |
| `ui/` | `shiba::ui` | Dear ImGui screens, widgets, theme, fonts, icons, translations, PDF/markdown/audio rendering | core, platform, net, ImGui, ImPlot, md4c, stb, nanosvg, miniaudio, PDFium |
| `app/` | none | `main()`, event loop, background engine wiring, tray, windows | everything |

Rules:
- `core` must compile and its tests must pass with no window system.
- No `#ifdef _WIN32` / `__APPLE__` outside `platform/` (and `app/` if unavoidable). Put platform code in `src/mac/`, `src/win/`, `src/linux/`; the build picks the right folder automatically (`cmake/ShibaModule.cmake`).
- Public headers live in `<module>/include/shiba/<module>/`. Everything in `src/` is private to the module.

## 2. Data model

`core/include/shiba/core/models.hpp` mirrors `src/shared/types.ts` field for field.
Field names stay camelCase **on purpose**: JSON import, export and the Supabase
`user_data.bundle` use the TypeScript key names, and keeping them identical makes
the mapping obvious. String-union types are `enum class`; their string forms
(exactly the TypeScript literals) live in `shiba/core/enums.hpp`. JSON conversion
for every model lives in `shiba/core/json_models.hpp`.

Do not change `models.hpp` casually: every other module compiles against it. If a
field is genuinely missing, add it with a comment naming the TypeScript source.

## 3. Threads

- **UI thread**: runs the SDL event loop and all ImGui code. Reads and writes the
  stores directly. SQLite queries used by screens must be fast (indexed); none should
  take more than a few milliseconds.
- **Engine thread**: app tracker, code tracker, watchers (alarms, deadlines,
  recurring tasks, calendar reminders, timer-task links). Writes through the same stores.
- **Worker threads**: network requests, imports, PDF rasterisation, icon extraction.
- The `core::Database` serialises access with a mutex, so stores are safe to call
  from any thread. SQLite runs in WAL mode.
- Work that must touch ImGui state from another thread goes through
  `core::MainQueue::post(fn)`; the UI thread drains it at the start of each frame.
- Stores publish `core::EventBus` topics when data changes. The app registers a wake
  hook so a publish from any thread wakes the event loop (SDL user event) and the
  next frame redraws.

## 4. Rendering rule: draw only when something changed

The loop blocks in `SDL_WaitEventTimeout`. It renders only after input, a
`MainQueue`/`EventBus` wake, or a timer tick requested by a screen
(`ui::requestRedrawIn(ms)`: once per second while a running timer is visible; every
frame only while an animated theme is visible and the window is focused). Hidden
to the tray means no rendering at all. Never add a loop that renders continuously.

## 5. Storage

- One SQLite file per identity: `<userData>/data/shiba.db` for guest,
  `<userData>/accounts/<userId>/data/shiba.db` for accounts (same folders the JSON
  files live in today).
- `<userData>` is `~/Library/Application Support/productivityhub` on macOS,
  `%APPDATA%/productivityhub` on Windows, `$XDG_CONFIG_HOME/productivityhub`
  (default `~/.config/productivityhub`) on Linux.
- **The environment variable `SHIBA_USER_DATA_DIR` overrides `<userData>`.** Every
  development run and every test must set it to a scratch folder.
- `auth.json` keeps its exact format and location; it decides the active identity.
- First open of an identity folder with JSON files and no `shiba.db` imports them
  (verifying counts and total tracked time) and leaves the JSON files untouched.
- Images and attachments stay as files in the identity folder, as today.

## 6. Build and test

From `native/`:

```sh
export CCACHE_BASEDIR="$(cd .. && pwd)"     # lets ccache share objects between build dirs
cmake -S . -B build/<your-name> -DCMAKE_BUILD_TYPE=Debug
cmake --build build/<your-name> -j3 --target <target>
ctest --test-dir build/<your-name> --output-on-failure
```

Targets: `shiba_core`, `shiba_platform`, `shiba_net`, `shiba_ui`, `ShibaTrack`,
`core_tests`, `net_tests`. Tests are doctest; put them in `tests/core/`, `tests/net/`,
`tests/golden/`; new files are picked up automatically after re-running CMake.

Third-party sources are already in `native/third_party/` (shared, read-only). Do
not edit `cmake/Dependencies.cmake`; if you need another library, say so in your
report and work around it meanwhile.

## 7. Safety rules for everyone working in this tree

1. **Never read from or write to the real user data folder**
   (`~/Library/Application Support/productivityhub`) except to *copy* it into a
   scratch folder for testing, and only if your task says so. Never modify it.
2. Never run, quit or modify the installed `/Applications/Shiba Track.app` or the
   Electron app. It is the owner's live tracker.
3. Do not bind port 51820 in tests; use port 0 (OS-assigned) or a random high port.
4. Do not run `git` commands that change state (commit, checkout, stash, reset,
   add). The coordinator commits.
5. Only edit files in the paths your task assigns you. Shared files you need
   changed: describe the change in your report.
6. Use your own build directory `build/<your-name>`; never delete other build dirs.
7. Keep the machine usable: build with `-j3`.
8. **Never capture the screen** (`screencapture` without `-l`, or any full-screen
   grab): it records the owner's private windows. To look at what the native UI
   renders, use the app's own screenshot mode, which renders off-screen and writes
   a PNG: `SHIBA_USER_DATA_DIR=<scratch> SHIBA_SCREENSHOT=<out.png>
   SHIBA_ROUTE=<route> SHIBA_THEME=<gradient id> "build/<you>/app/Shiba Track.app/Contents/MacOS/Shiba Track"`
   (window 1200x800, exits after writing the file).

## 8. Conventions

- C++20. Types `PascalCase`, functions and variables `camelCase` (mirrors the
  TypeScript names, which makes porting reviewable), constants `kPascalCase`,
  files `snake_case.hpp/.cpp`.
- Port function by function and keep the TypeScript function name where it exists
  (`listTimers`, `createTimer`, `computeTotalTrackedMs`). Keep the TypeScript
  comments that explain *why*.
- Public APIs do not throw across module boundaries: return `std::optional`,
  `bool`, or a small result struct with an error string. Exceptions are fine inside
  a module.
- Local-time maths (days, weeks, months) must match JavaScript `Date` in the
  user's local time zone. Use the helpers in `shiba/core/time_util.hpp`.
- No new global singletons except the ones listed here: `core::EventBus`,
  `core::MainQueue`, and the app's single `ui::AppContext`.
