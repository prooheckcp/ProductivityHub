<p align="center">
  <img src="Logos/LogoText.png" alt="Shiba Track" width="360" />
</p>

<p align="center">
  <b>🐕 Your productivity, tracked, timed, and gently supervised by a Shiba Inu.</b>
</p>

---

## 🌸 What is this?

**Shiba Track** is a desktop app (native C++ with Dear ImGui and SDL3) that keeps all your productivity tools in one place:

- ⏱️ **Time Tracker** — create timers, run them, and see where your time actually goes
- ✅ **To-Do** — projects, categories, sprints, priorities, subtasks, and task states (to-do → in progress → under review → finished)
- 📝 **Notes** and 📅 **Calendar**
- 📊 **Stats** — breakdowns for timers, tracked apps, coding time and completed to-dos, with custom date ranges
- 🏆 **Achievements** and leaderboards
- 🎨 **Themes** — static colours and animated scenes, each with its own light or dark interface
- 📌 **Overlay and tray** — pinned timers on your desktop, timer controls in the menu bar

Your data lives on your machine; signing in is optional and backs it up to the cloud.

## 🚀 Getting started

Everything lives in [`native/`](native/). You need CMake 3.24+ and a C++20 compiler.

```bash
cd native
cmake -S . -B build/main -DCMAKE_BUILD_TYPE=Release
cmake --build build/main -j
```

Cloud settings (Supabase URL and key, Google client id) are read from `.env` in the repo root at configure time; see [`.env.example`](.env.example). Without them the app runs in local-only mode.

## 📦 Bundling the app

```bash
native/packaging/macos/package.sh --universal     # .app and .dmg
native/packaging/windows/package.ps1              # Windows
native/packaging/linux/package.sh                 # Linux
```

Output goes to `native/dist/`. See [`native/ARCHITECTURE.md`](native/ARCHITECTURE.md) for how the code is laid out.

## 🧩 Also in this repo

- [`vscode-extension/`](vscode-extension/) — sends coding time to the desktop app
- [`supabase/`](supabase/) and [`docs/`](docs/) — cloud functions and database schema

## 🛠️ Tech stack

C++20 · Dear ImGui · SDL3 · SQLite · CMake

---

<p align="center">
  Made with ❤️ by <b>Prooheckcp</b> 🐶
</p>
