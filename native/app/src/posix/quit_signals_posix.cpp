#include <SDL3/SDL.h>
#include <signal.h>

#include <thread>

#include "quit_signals.hpp"

void watchQuitSignals() {
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  sigset_t set;
  sigemptyset(&set);
  sigaddset(&set, SIGINT);
  sigaddset(&set, SIGTERM);
  pthread_sigmask(SIG_BLOCK, &set, nullptr);
  std::thread([set] {
    int sig = 0;
    while (sigwait(&set, &sig) == 0) {
      SDL_Event ev{};
      ev.type = SDL_EVENT_QUIT;
      if (!SDL_PushEvent(&ev)) _Exit(0);  // events not up yet: nothing to save
    }
  }).detach();
}
