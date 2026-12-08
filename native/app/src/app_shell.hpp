// Process-level hooks the Electron app got from its `app` object.
#pragma once

#include <functional>

// index.ts app.on('activate'): macOS calls this when the Dock icon is clicked
// (applicationShouldHandleReopen). SDL has no handler for it, so the app adds
// one to SDL's application delegate. Main thread. No-op on Windows and Linux,
// where the tray and a second launch reopen the window.
void installReopenHandler(std::function<void()> onReopen);
