# Native rewrite progress

Plan: `docs/dear-imgui-rewrite-plan.md`. Rules and contracts: `native/ARCHITECTURE.md`.
Deviations from the Electron app: `docs/native-deviations.md`.

## Status

| Phase | State | Notes |
|---|---|---|
| 0. Skeleton and risk checks | in progress | CMake + pinned deps build on macOS. Idle check: 69 MB, ~0% CPU with window open. |
| 1. Core library and storage | wave B | agents: core-data, core-logic |
| 2. Background engine and platform layers | wave B | agents: platform, net |
| 3. Interface foundation | wave B | agent: ui-foundation |
| 4. Screens | wave C | |
| 5. Accounts and cloud | wave C | |
| 6. Animated themes | wave C | |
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
