// Phase 0 skeleton: window + Dear ImGui + event-driven loop.
// Replaced by the real wiring in the integration phase (see native/ARCHITECTURE.md).
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

int main(int, char**) {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  SDL_Window* window = SDL_CreateWindow("Shiba Track", 1200, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  SDL_SetRenderVSync(renderer, 1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);

  bool running = true;
  int pendingFrames = 2;  // ImGui needs a couple of frames to settle after input
  while (running) {
    SDL_Event ev;
    // Block until something happens; never spin when idle.
    const bool got = pendingFrames > 0 ? SDL_PollEvent(&ev) : SDL_WaitEventTimeout(&ev, 1000);
    if (got) {
      do {
        ImGui_ImplSDL3_ProcessEvent(&ev);
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
      } while (SDL_PollEvent(&ev));
      pendingFrames = 2;
    }
    if (pendingFrames <= 0) continue;
    --pendingFrames;

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGui::Begin("Shiba Track");
    ImGui::Text("Native skeleton running.");
    ImGui::End();
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 99, 102, 241, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
  }

  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
