// Draws Dear ImGui draw data with SDL_Renderer: a drop-in replacement for
// ImGui_ImplSDLRenderer3_RenderDrawData() without its quadratic per-command cost.
//
// The stock backend hands SDL_RenderGeometryRaw() every vertex from the
// command's VtxOffset to the end of the draw list, for every draw command. Both
// the backend (8-bit to float colour conversion) and SDL (the texture-address
// UV scan) then walk all of those vertices, so a list of V vertices and C
// commands costs O(V * C) per frame. With glass panels, shadows and text that
// was most of the process CPU while an animated theme ran. Here colours are
// converted once per list and each command passes only the vertex range its
// indices use (indices rebased to it): O(V + I) per frame, identical output.
//
// Texture creation/updates still go through the stock backend
// (ImGui_ImplSDLRenderer3_UpdateTexture), so it must be initialised as usual.
//
// SHIBA_RENDER_STATS=1 logs lists / commands / vertices / indices drawn per second.
#pragma once

struct ImDrawData;
struct SDL_Renderer;

void renderImGuiDrawData(ImDrawData* drawData, SDL_Renderer* renderer);
