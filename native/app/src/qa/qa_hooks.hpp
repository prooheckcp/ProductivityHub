// QA harness side doors (dev builds only, see qa_harness.hpp). While the QA
// mode runs, URL opens and native file dialogs never reach the OS: they are
// recorded, and file dialogs answer with what the script queued (default:
// cancelled), on the next frame like a real dialog would.
#pragma once

#if !defined(SHIBA_RELEASE_IDENTITY)

#include <SDL3/SDL.h>

namespace qa {

// True while a QA script runs (set before the first frame).
bool active();
// Records an SDL_OpenURL / ImGui open-in-shell request instead of opening it.
void recordOpenUrl(const char* url);
// Answers a file dialog request (SDL_FILEDIALOG_*) from the script's queue.
void answerFileDialog(int type, SDL_DialogFileCallback callback, void* userdata);

}  // namespace qa

#endif
