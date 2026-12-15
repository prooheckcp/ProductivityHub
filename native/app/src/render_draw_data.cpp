#include "render_draw_data.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <vector>

namespace {

struct ScaleBackup {
  SDL_Texture* texture;
  SDL_ScaleMode mode;  // SDL_SCALEMODE_INVALID: already restored
};

// Same semantics as the stock backend's ImGui_ImplSDLRenderer3_TexScaleModeUpdate():
// enforce the render state's sampler on the texture (remembering its own mode),
// or with SDL_SCALEMODE_INVALID ("from texture") put the texture's mode back.
void updateScaleMode(SDL_Renderer* r, SDL_Texture* tex, SDL_ScaleMode desired, std::vector<ScaleBackup>& backups) {
  if (tex == nullptr) return;
  if (desired != SDL_SCALEMODE_INVALID) {
    SDL_ScaleMode cur = desired;
    if (!SDL_GetTextureScaleMode(tex, &cur) || cur == desired) return;
    SDL_FlushRenderer(r);
    SDL_SetTextureScaleMode(tex, desired);
    for (ScaleBackup& b : backups)
      if (b.texture == tex) {
        if (b.mode == SDL_SCALEMODE_INVALID) b.mode = cur;
        return;
      }
    backups.push_back({tex, cur});
  } else {
    for (ScaleBackup& b : backups)
      if (b.texture == tex && b.mode != SDL_SCALEMODE_INVALID) {
        SDL_FlushRenderer(r);
        SDL_SetTextureScaleMode(tex, b.mode);
        b.mode = SDL_SCALEMODE_INVALID;
        return;
      }
  }
}

bool statsEnabled() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_RENDER_STATS");
    return v != nullptr && v[0] == '1';
  }();
  return on;
}

struct Stats {
  long long lists = 0, cmds = 0, vtx = 0, idx = 0, calls = 0;
  std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();
};

}  // namespace

void renderImGuiDrawData(ImDrawData* dd, SDL_Renderer* renderer) {
  // Render scale: as the stock backend (SDL already scales when a render scale is set).
  float rsx = 1.0f, rsy = 1.0f;
  SDL_GetRenderScale(renderer, &rsx, &rsy);
  const ImVec2 renderScale(rsx == 1.0f ? dd->FramebufferScale.x : 1.0f, rsy == 1.0f ? dd->FramebufferScale.y : 1.0f);
  const int fbWidth = static_cast<int>(dd->DisplaySize.x * renderScale.x);
  const int fbHeight = static_cast<int>(dd->DisplaySize.y * renderScale.y);
  if (fbWidth <= 0 || fbHeight <= 0) return;

  if (dd->Textures != nullptr)
    for (ImTextureData* tex : *dd->Textures)
      if (tex->Status != ImTextureStatus_OK) ImGui_ImplSDLRenderer3_UpdateTexture(tex);

  const bool oldViewportSet = SDL_RenderViewportSet(renderer);
  const bool oldClipEnabled = SDL_RenderClipEnabled(renderer);
  SDL_Rect oldViewport{}, oldClip{};
  SDL_GetRenderViewport(renderer, &oldViewport);
  SDL_GetRenderClipRect(renderer, &oldClip);

  ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
  ImGui_ImplSDLRenderer3_RenderState state{renderer, SDL_SCALEMODE_LINEAR};
  pio.Renderer_RenderState = &state;
  auto setupState = [&] {
    SDL_SetRenderViewport(renderer, nullptr);
    SDL_SetRenderClipRect(renderer, nullptr);
    state.CurrentScaleMode = SDL_SCALEMODE_LINEAR;
  };
  setupState();

  static std::vector<SDL_FColor> colors;
  static std::vector<ImDrawIdx> indices;
  static std::vector<ScaleBackup> backups;
  backups.clear();
  static Stats stats;

  const ImVec2 clipOff = dd->DisplayPos;
  for (const ImDrawList* list : dd->CmdLists) {
    const ImDrawVert* vtx = list->VtxBuffer.Data;
    const ImDrawIdx* idx = list->IdxBuffer.Data;
    const int nv = list->VtxBuffer.Size;
    // Colours once per list (the stock backend redoes this for every command).
    colors.resize(static_cast<size_t>(nv));
    constexpr float k = 1.0f / 255.0f;
    for (int i = 0; i < nv; ++i) {
      const ImU32 c = vtx[i].col;
      colors[static_cast<size_t>(i)] = SDL_FColor{static_cast<float>((c >> IM_COL32_R_SHIFT) & 0xFF) * k,
                                                  static_cast<float>((c >> IM_COL32_G_SHIFT) & 0xFF) * k,
                                                  static_cast<float>((c >> IM_COL32_B_SHIFT) & 0xFF) * k,
                                                  static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * k};
    }
    if (statsEnabled()) {
      ++stats.lists;
      stats.vtx += nv;
      stats.idx += list->IdxBuffer.Size;
    }
    for (const ImDrawCmd& cmd : list->CmdBuffer) {
      if (cmd.UserCallback != nullptr) {
        if (cmd.UserCallback == pio.DrawCallback_ResetRenderState) setupState();
        else cmd.UserCallback(list, &cmd);
        continue;
      }
      if (cmd.ElemCount == 0) continue;
      ImVec2 cmin((cmd.ClipRect.x - clipOff.x) * renderScale.x, (cmd.ClipRect.y - clipOff.y) * renderScale.y);
      ImVec2 cmax((cmd.ClipRect.z - clipOff.x) * renderScale.x, (cmd.ClipRect.w - clipOff.y) * renderScale.y);
      cmin.x = std::max(cmin.x, 0.0f);
      cmin.y = std::max(cmin.y, 0.0f);
      cmax.x = std::min(cmax.x, static_cast<float>(fbWidth));
      cmax.y = std::min(cmax.y, static_cast<float>(fbHeight));
      if (cmax.x <= cmin.x || cmax.y <= cmin.y) continue;
      const SDL_Rect clip{static_cast<int>(cmin.x), static_cast<int>(cmin.y), static_cast<int>(cmax.x - cmin.x),
                          static_cast<int>(cmax.y - cmin.y)};
      SDL_SetRenderClipRect(renderer, &clip);

      SDL_Texture* tex = reinterpret_cast<SDL_Texture*>(static_cast<intptr_t>(cmd.GetTexID()));
      updateScaleMode(renderer, tex, state.CurrentScaleMode, backups);

      // Only the vertices this command's indices reach, indices rebased onto them.
      const ImDrawIdx* ci = idx + cmd.IdxOffset;
      ImDrawIdx lo = ci[0], hi = ci[0];
      for (unsigned i = 1; i < cmd.ElemCount; ++i) {
        lo = std::min(lo, ci[i]);
        hi = std::max(hi, ci[i]);
      }
      indices.resize(cmd.ElemCount);
      for (unsigned i = 0; i < cmd.ElemCount; ++i) indices[i] = static_cast<ImDrawIdx>(ci[i] - lo);
      const size_t first = static_cast<size_t>(cmd.VtxOffset) + lo;
      const int count = static_cast<int>(hi - lo) + 1;
      const ImDrawVert* v0 = vtx + first;
      SDL_RenderGeometryRaw(renderer, tex, reinterpret_cast<const float*>(&v0->pos), static_cast<int>(sizeof(ImDrawVert)),
                            colors.data() + first, static_cast<int>(sizeof(SDL_FColor)), reinterpret_cast<const float*>(&v0->uv),
                            static_cast<int>(sizeof(ImDrawVert)), count, indices.data(), static_cast<int>(cmd.ElemCount),
                            static_cast<int>(sizeof(ImDrawIdx)));
      if (statsEnabled()) ++stats.cmds;
    }
  }
  pio.Renderer_RenderState = nullptr;

  SDL_SetRenderViewport(renderer, oldViewportSet ? &oldViewport : nullptr);
  SDL_SetRenderClipRect(renderer, oldClipEnabled ? &oldClip : nullptr);
  bool anyBackup = false;
  for (const ScaleBackup& b : backups) anyBackup |= b.mode != SDL_SCALEMODE_INVALID;
  if (anyBackup) {
    SDL_FlushRenderer(renderer);
    for (const ScaleBackup& b : backups)
      if (b.mode != SDL_SCALEMODE_INVALID) SDL_SetTextureScaleMode(b.texture, b.mode);
  }

  if (statsEnabled()) {
    ++stats.calls;
    const auto now = std::chrono::steady_clock::now();
    if (now - stats.since >= std::chrono::seconds(1)) {
      const double s = std::chrono::duration<double>(now - stats.since).count();
      SDL_Log("[render] %.1f calls/s, per call: %.1f lists, %.0f cmds, %.0f vtx, %.0f idx", stats.calls / s,
              static_cast<double>(stats.lists) / stats.calls, static_cast<double>(stats.cmds) / stats.calls,
              static_cast<double>(stats.vtx) / stats.calls, static_cast<double>(stats.idx) / stats.calls);
      stats = Stats{};
    }
  }
}
