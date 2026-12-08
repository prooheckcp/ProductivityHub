# Native rewrite progress

Plan: `docs/dear-imgui-rewrite-plan.md`. Rules and contracts: `native/ARCHITECTURE.md`.
Deviations from the Electron app: `docs/native-deviations.md`.

## Status

| Phase | State | Notes |
|---|---|---|
| 0. Skeleton and risk checks | done | CMake + pinned deps build on macOS. Idle check: 69 MB, ~0% CPU with window open. |
| 1. Core library and storage | done | real-data import verified; 15,902 golden checks |
| 2. Background engine and platform layers | done (macOS) | hidden in tray 0.02% CPU, ~16 MB; Win/Linux untested at runtime |
| 3. Interface foundation | done | idle: 0 frames, 0% CPU, ~47 MB visible |
| 4. Screens | done | every route ported; screenshot-checked on a copy of real data |
| 5. Accounts and cloud | done, not yet live-tested | owner does the first real sign-in |
| 6. Animated themes | done | all 15 scenes ported, none dropped; ~10% CPU while animating |
| 7. Packaging and cutover | wave D | Windows/Linux runtime checks need the owner's machines |

## Deviations from the plan

- Dependencies are pinned with CMake FetchContent into a shared `native/third_party/`
  instead of vcpkg manifest mode: no extra tool to install, and parallel build
  directories share one copy of the sources.
- Rendering uses SDL3's built-in renderer backend (`imgui_impl_sdlrenderer3`).

## Log

- 2026-12-08: plan committed; skeleton builds (`ShibaTrack.app`, `core_tests`,
  `net_tests`); Phase 0 idle check passed with the window open.
- 2026-12-08: shared core helpers committed (time_util, ids, EventBus, MainQueue).
  Wave B started with five parallel agents: core-data, core-logic, platform, net,
  ui-foundation.
- 2026-12-08: Wave B finished and committed (core-data, core-logic, platform, net,
  ui-foundation). Stores wired into the UI. Wave C started with eight agents:
  app-wiring, screens-timers, screens-stats, screens-todo-notes, screens-calendar,
  accounts, themes-a, themes-b.
- 2026-12-08: Wave C finished and committed. Integration: modal sweep fix, dev
  bundle id (no shibatrack:// claim), public accounts header, SF Mono fallback.
  All suites pass (core 54, net 51, platform 22, app 6). Deviations collected in
  docs/native-deviations.md. Next: Wave D (packaging, CI, cutover).
