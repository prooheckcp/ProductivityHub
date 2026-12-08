# Native app: differences from the Electron app

Everything the C++ / Dear ImGui port does differently on purpose, or cannot match
exactly. Collected from the agents' reports; update it when something changes.

## Behaviour changes (deliberate)

- **Storage**: one SQLite database per identity instead of JSON files. The first
  launch imports the JSON files, verifies row counts and tracked-time totals, and
  leaves the JSON files untouched. A corrupt JSON file fails the import instead of
  being treated as empty (the Electron app would silently lose that data).
- **Backups** keep copies of `shiba.db` (`VACUUM INTO`), not of the JSON files.
- **Sign-in after upgrade**: the Supabase session and Google tokens lived in
  Chromium storage and Electron safeStorage; they are not migrated. Users sign in
  and reconnect Google Calendar once (a one-time note explains this).
- **Sign out** always clears the local session (auth-js could keep it if the
  refresh failed first, silently signing the user back in).
- **Failed cloud pull at sign-in never leads to a push**: uploads are held until a
  later pull succeeds. Electron could push an empty bundle over the cloud copy.
- **DST hang fix**: `intervalDetail.ts` `splitByDay` loops forever for sessions in
  the last hour of a DST fall-back day; the port moves to the next local midnight.
- **Note autosave** only writes when something changed (Electron also saved on
  open/close, bumping the note's date), and saves with the note's current group.
- **App names**: recorded exactly as the Electron app did (System Events process
  name, e.g. "Code"), so old and new sessions line up.
- **Heartbeat server** uses Content-Length framing (Node used chunked) and an
  exclusive bind; status codes, headers and bodies match.
- **Sync** builds the bundle only when a backup is due and the data changed.
- **Settings**: unknown legacy keys (e.g. `buttonGradient`) are dropped on save.
- **Achievement export order**: unlocked ids are listed alphabetically.

## Visual gaps (closest match chosen)

- No colour emoji (FreeType built without PNG): flags show as ISO codes, medals
  are drawn discs, emoji are stripped from theme names, 👾/💥 in arcade themes are
  vector drawings.
- No letter-spacing / text tracking; no italic font (task titles in the calendar).
- No backdrop blur.
- Native date/time pickers and selects are custom ImGui controls.
- Chart layout (Recharts) is approximated.
- Infinite shine/pulse CSS animations are static (render on demand); the
  overlay's live-dot pulse is static.
- Canvas `lighter` blending and `shadowBlur` are approximated in a few scenes.
- Textareas grow with content instead of a resize handle.

## Platform differences

- **Windows tray**: left click opens the menu (SDL_Tray has no icon-click
  callback), so "Open Shiba Track" is the first item.
- **macOS overlay** is a plain NSWindow, not a non-activating panel; clicking it
  can activate the app (the main window is not raised).
- **File drops from Finder** into notes are not supported (in-app drag works).
- **Dev builds** use bundle id `com.shibatracker.app.dev` and do not claim the
  `shibatrack://` scheme; release builds (`SHIBA_RELEASE_IDENTITY=ON`) do.

## Not persisted yet (Electron kept them in localStorage)

- Calendar "show alarms / task deadlines" toggles.
- Notes sidebar collapsed groups / expanded notes.

## Performance

- Hidden in the tray: ~0.02% CPU, ~16 MB (Electron: 210–250 MB).
- Window visible and idle: 0 frames, 0% CPU, ~47 MB.
- Animated themes: ~10% CPU while visible and focused; paused otherwise. A
  possible follow-up is the SDL GPU backend instead of the SDL renderer.
- Recording an app switch: ~0.05 ms (Electron: ~235 ms rewriting a 16.9 MB file).
