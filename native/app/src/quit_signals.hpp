// SIGINT / SIGTERM handling. SDL's own handler only sets a flag that is seen
// on the next event pump, so an idle loop blocked in SDL_WaitEvent would never
// notice it. Instead a watcher thread waits for the signals and pushes
// SDL_EVENT_QUIT, which wakes the loop. Call first thing in main(), before any
// thread exists, so every later thread inherits the blocked signal mask.
#pragma once

void watchQuitSignals();
