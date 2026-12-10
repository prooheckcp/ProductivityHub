#include "shiba/ui/glass.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "shiba/ui/backgrounds.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/theme_scenes.hpp"

namespace shiba::ui {
namespace {

struct Backdrop {
  glass_backend::Targets targets;
  ImGuiContext* context = nullptr;  // the context the targets belong to
  ImDrawList* list = nullptr;
  ImDrawData drawData;
  // What the cached texture shows.
  const Gradient* gradient = nullptr;
  bool full = false;  // full-strength wallpaper (wallpaper mode) vs the quiet canvas
  ImVec2 min, max;
  ImVec2 pixelSize;
  uint64_t hash = 0;
  int generation = 0, renderedGeneration = -1;
  bool valid = false;        // the texture holds a rendered background
  bool needsRender = false;  // the list holds a newer background than the texture
  int lastFrame = -1;        // frame of the last drawBackdrop()
};
Backdrop g_bd;

// The cached background (`sharp`) is all panels need now that they are flat;
// the blurred copy is optional (the app no longer builds it by default).
bool backendReady() { return g_bd.targets.sharp != ImTextureID_Invalid && g_bd.context == ImGui::GetCurrentContext(); }

uint64_t fnv(uint64_t h, const void* data, size_t n) {
  const auto* p = static_cast<const unsigned char*>(data);
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  return h;
}

// Content hash of a recorded list: counts, a strided sample of the vertices
// (at most ~4k, so busy scenes stay cheap) and per-command texture and clip
// state. A texture still uploading (or updating) counts as a change.
uint64_t hashList(const ImDrawList* l, bool* textureBusy) {
  uint64_t h = 1469598103934665603ull;
  const int nv = l->VtxBuffer.Size, ni = l->IdxBuffer.Size;
  h = fnv(h, &nv, sizeof nv);
  h = fnv(h, &ni, sizeof ni);
  const int stride = std::max(1, nv / 4096);
  for (int i = 0; i < nv; i += stride) {
    const ImDrawVert& v = l->VtxBuffer.Data[i];
    h = fnv(h, &v.pos, sizeof v.pos);
    h = fnv(h, &v.col, sizeof v.col);
  }
  if (nv > 0) h = fnv(h, &l->VtxBuffer.Data[nv - 1], sizeof(ImDrawVert));
  for (const ImDrawCmd& c : l->CmdBuffer) {
    h = fnv(h, &c.ClipRect, sizeof c.ClipRect);
    h = fnv(h, &c.ElemCount, sizeof c.ElemCount);
    const void* td = c.TexRef._TexData;
    h = fnv(h, &td, sizeof td);
    h = fnv(h, &c.TexRef._TexID, sizeof c.TexRef._TexID);
    if (c.TexRef._TexData != nullptr && c.TexRef._TexData->Status != ImTextureStatus_OK) *textureBusy = true;
  }
  return h;
}

float levelRounding(const GlassStyle& s) { return s.rounding >= 0.0f ? s.rounding : tokens().radiusLg; }

ImU32 levelTint(const GlassStyle& s) {
  if (s.tint != 0) return s.tint;
  const Tokens& t = tokens();
  switch (s.level) {
    case GlassLevel::Raised: return t.glassTintRaised;
    case GlassLevel::Chrome: return t.glassTintChrome;
    case GlassLevel::Card: break;
  }
  return t.glassTint;
}

// Multiplies the alpha of vertices [v0, end) by a top-down fade over `fadeH`.
void fadeDown(ImDrawList* dl, int v0, float top, float fadeH, float alpha) {
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float k = std::clamp(1.0f - (v.pos.y - top) / fadeH, 0.0f, 1.0f);
    const float a = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    v.col = setAlpha(v.col, a * k * alpha);
  }
}

}  // namespace

// ---- Panels --------------------------------------------------------------------------

void drawGlassShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float opacity, float elevation) {
  const Tokens& t = tokens();
  Shadow near = t.glassShadowNear;
  near.color = withAlpha(near.color, opacity);
  Shadow far = t.glassShadowFar;
  far.color = withAlpha(far.color, std::min(1.0f, opacity * (1.0f + 0.6f * elevation)));
  far.offsetY += 4.0f * elevation;
  far.blur += 8.0f * elevation;
  drawShadow(dl, min, max, rounding, far);
  drawShadow(dl, min, max, rounding, near);
}

void drawInnerHighlight(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 color, ImDrawFlags flags) {
  const float h = max.y - min.y;
  if (h < 4.0f || (color >> IM_COL32_A_SHIFT) == 0) return;
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRect(ImVec2(min.x + 0.5f, min.y + 0.5f), ImVec2(max.x - 0.5f, max.y - 0.5f), color, std::max(0.0f, rounding - 0.5f), 1.0f,
              flags);
  fadeDown(dl, v0, min.y, std::clamp(rounding + 2.0f, 6.0f, std::min(h, 14.0f)), 1.0f);
}

bool drawBlurredBackdrop(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float alpha, ImDrawFlags flags) {
  if (!backdropBlurAvailable() || g_bd.targets.blurred == ImTextureID_Invalid) return false;
  const ImVec2 size(g_bd.max.x - g_bd.min.x, g_bd.max.y - g_bd.min.y);
  if (size.x <= 0 || size.y <= 0) return false;
  const ImVec2 uv0((min.x - g_bd.min.x) / size.x, (min.y - g_bd.min.y) / size.y);
  const ImVec2 uv1((max.x - g_bd.min.x) / size.x, (max.y - g_bd.min.y) / size.y);
  dl->AddImageRounded(ImTextureRef(g_bd.targets.blurred), min, max, uv0, uv1, setAlpha(IM_COL32_WHITE, alpha), rounding, flags);
  return true;
}

void glassPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, const GlassStyle& s) {
  // Flat panels (Linear / Raycast): a solid surface per level and a 1px white
  // hairline. No blur, no inner highlight; only raised panels (popovers, menus,
  // toasts, modals) keep a small shadow so they separate from what is under them.
  if (max.x - min.x < 1.0f || max.y - min.y < 1.0f || s.opacity <= 0.0f) return;
  const Tokens& t = tokens();
  const float r = std::min(levelRounding(s), std::min(max.x - min.x, max.y - min.y) * 0.5f);
  const float op = s.opacity * ImGui::GetStyle().Alpha;
  const bool raised = s.level == GlassLevel::Raised;
  if (s.shadow && raised) drawGlassShadow(dl, min, max, r, op, s.elevation);
  dl->AddRectFilled(min, max, withAlpha(levelTint(s), op), r, s.flags);
  if (s.border) {
    // Cards: `elevation` (hover) brightens the hairline (7% -> 12% white) instead of a shadow.
    const ImU32 border = raised ? setAlpha(IM_COL32_WHITE, 0.09f) : mix(t.borderHover, t.glassBorder, std::clamp(s.elevation, 0.0f, 1.0f));
    dl->AddRect(min, max, withAlpha(border, op), r, 1.0f, s.flags);
  }
}

// ---- Backdrop ------------------------------------------------------------------------

void drawBackdrop(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  if (!backendReady()) {
    drawAppBackground(dl, min, max);
    return;
  }
  const Tokens& t = tokens();
  const bool full = appBackgroundFullStrength();
  const bool keyChanged = t.gradient != g_bd.gradient || full != g_bd.full || min.x != g_bd.min.x || min.y != g_bd.min.y || max.x != g_bd.max.x ||
                          max.y != g_bd.max.y || g_bd.targets.pixelSize.x != g_bd.pixelSize.x ||
                          g_bd.targets.pixelSize.y != g_bd.pixelSize.y || g_bd.generation != g_bd.renderedGeneration;
  const bool animated = t.gradient != nullptr && !t.gradient->decoration.empty() && hasThemeScene(t.gradient->decoration);
  if (keyChanged || animated || !g_bd.valid) {
    if (g_bd.list == nullptr) g_bd.list = IM_NEW(ImDrawList)(ImGui::GetDrawListSharedData());
    ImDrawList* l = g_bd.list;
    l->_ResetForNewFrame();
    l->_SetPixelDensity(dl->_InvFringeScale);
    l->PushClipRect(min, max, false);
    l->PushTexture(ImGui::GetIO().Fonts->TexRef);
    drawAppBackground(l, min, max);
    l->_PopUnusedDrawCmd();
    if (animated && sceneDrewThisFrame()) {
      // The scene produced a new image this frame: it changed, no need to hash
      // it to find out. The next paused frame hashes against 0 and re-renders once.
      g_bd.needsRender = true;
      g_bd.hash = 0;
    } else {
      bool busy = false;
      const uint64_t h = hashList(l, &busy);
      if (keyChanged || busy || !g_bd.valid || h != g_bd.hash) g_bd.needsRender = true;
      g_bd.hash = h;
    }
    g_bd.gradient = t.gradient;
    g_bd.full = full;
    g_bd.min = min;
    g_bd.max = max;
    g_bd.pixelSize = g_bd.targets.pixelSize;
    g_bd.renderedGeneration = g_bd.generation;
  }
  g_bd.lastFrame = ImGui::GetFrameCount();
  dl->AddImage(ImTextureRef(g_bd.targets.sharp), min, max);
}

void invalidateBackdrop() {
  ++g_bd.generation;
  g_bd.valid = false;
}

bool backdropBlurAvailable() { return backendReady() && g_bd.lastFrame == ImGui::GetFrameCount() && (g_bd.valid || g_bd.needsRender); }

namespace glass_backend {

void setTargets(const Targets& targets) {
  if (targets.sharp != g_bd.targets.sharp || targets.blurred != g_bd.targets.blurred || targets.pixelSize.x != g_bd.targets.pixelSize.x ||
      targets.pixelSize.y != g_bd.targets.pixelSize.y)
    invalidateBackdrop();
  g_bd.targets = targets;
  g_bd.context = ImGui::GetCurrentContext();
}

ImDrawData* pendingBackdrop() {
  if (!backendReady() || !g_bd.needsRender || g_bd.list == nullptr || g_bd.lastFrame != ImGui::GetFrameCount()) return nullptr;
  ImDrawData& d = g_bd.drawData;
  d.Clear();
  d.Valid = true;
  d.CmdLists.push_back(g_bd.list);
  d.TotalVtxCount = g_bd.list->VtxBuffer.Size;
  d.TotalIdxCount = g_bd.list->IdxBuffer.Size;
  d.DisplayPos = g_bd.min;
  d.DisplaySize = ImVec2(g_bd.max.x - g_bd.min.x, g_bd.max.y - g_bd.min.y);
  d.FramebufferScale = ImGui::GetIO().DisplayFramebufferScale;
  // Textures the background uses (atlas, scene layers) are created/updated first.
  d.Textures = &ImGui::GetPlatformIO().Textures;
  d.OwnerViewport = ImGui::GetMainViewport();
  return &d;
}

void backdropRendered() {
  g_bd.needsRender = false;
  g_bd.valid = true;
}

void shutdown() {
  if (g_bd.list != nullptr) IM_DELETE(g_bd.list);
  g_bd = Backdrop{};
}

}  // namespace glass_backend

}  // namespace shiba::ui
