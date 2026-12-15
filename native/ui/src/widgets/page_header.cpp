#include "shiba/ui/widgets/page_header.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {
namespace {

float g_trailingInset = 0.0f;

// A soft local glow behind text that sits on a busy animated wallpaper: the
// opposite of the text colour, strongest under the glyphs and fading out
// smoothly (no visible edge) ~28px past them, so it reads as light falloff
// rather than a box. Static colour themes are smooth gradients and need none
// (the text shadow is enough there).
void legibilityGlow(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  const Tokens& t = tokens();
  if (t.gradient == nullptr || t.gradient->kind != ThemeKind::Effect || max.x <= min.x || max.y <= min.y) return;
  const bool lightText = luminance(t.onBgText) > 0.45f;
  const ImU32 col = lightText ? rgba(6, 8, 16, 0.22f) : rgba(255, 255, 255, 0.5f);  // dark wallpapers need only a faint lift
  const float peak = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  constexpr float kFeather = 28.0f, kCell = 6.0f;
  // Inner rounded box: the text block pulled in a little; the falloff starts
  // inside it, so the core is not flat.
  const float h = max.y - min.y;
  const ImVec2 bmin(min.x + 4.0f, min.y + h * 0.22f), bmax(max.x - 4.0f, max.y - h * 0.22f);
  const ImVec2 bc((bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f), half((bmax.x - bmin.x) * 0.5f, (bmax.y - bmin.y) * 0.5f);
  const float rr = std::min(half.x, half.y);
  auto alphaAt = [&](float x, float y) {
    // Signed distance to the rounded box.
    const float qx = std::fabs(x - bc.x) - half.x + rr, qy = std::fabs(y - bc.y) - half.y + rr;
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    const float d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - rr;
    const float k = std::clamp((d + kFeather * 0.35f) / (kFeather * 1.35f), 0.0f, 1.0f);
    return peak * (1.0f - k * k * (3.0f - 2.0f * k));  // 1 - smoothstep
  };
  const ImVec2 gmin(bmin.x - kFeather, bmin.y - kFeather), gmax(bmax.x + kFeather, bmax.y + kFeather);
  const int nx = std::max(2, static_cast<int>(std::ceil((gmax.x - gmin.x) / kCell)));
  const int ny = std::max(2, static_cast<int>(std::ceil((gmax.y - gmin.y) / kCell)));
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  const ImDrawFlags saved = dl->Flags;
  dl->Flags &= ~ImDrawFlags_AAFill;
  dl->PrimReserve(nx * ny * 6, (nx + 1) * (ny + 1));
  const unsigned base = dl->_VtxCurrentIdx;
  for (int j = 0; j <= ny; ++j)
    for (int i = 0; i <= nx; ++i) {
      const float x = gmin.x + (gmax.x - gmin.x) * i / nx, y = gmin.y + (gmax.y - gmin.y) * j / ny;
      dl->PrimWriteVtx(ImVec2(x, y), uv, setAlpha(col, alphaAt(x, y)));
    }
  for (int j = 0; j < ny; ++j)
    for (int i = 0; i < nx; ++i) {
      const auto a = static_cast<ImDrawIdx>(base + j * (nx + 1) + i), b = static_cast<ImDrawIdx>(a + 1);
      const auto c = static_cast<ImDrawIdx>(a + nx + 1), d = static_cast<ImDrawIdx>(c + 1);
      dl->PrimWriteIdx(a);
      dl->PrimWriteIdx(b);
      dl->PrimWriteIdx(d);
      dl->PrimWriteIdx(a);
      dl->PrimWriteIdx(d);
      dl->PrimWriteIdx(c);
    }
  dl->Flags = saved;
}

}  // namespace

void setPageHeaderTrailingInset(float px) { g_trailingInset = std::max(0.0f, px); }

void pageHeader(const std::string& title, const std::string& subtitle, const std::function<void()>& actions) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const Tokens& t = tokens();
  const ImVec2 start = window->DC.CursorPos;
  const float fullW = ImGui::GetContentRegionAvail().x;
  const float avail = std::max(80.0f, fullW - g_trailingInset);
  ImGui::PushID("##page-header");
  const ImGuiID widthKey = ImGui::GetID("actions-w");
  const ImGuiID heightKey = ImGui::GetID("actions-h");
  const float actionsW = actions ? window->StateStorage.GetFloat(widthKey, 0.0f) : 0.0f;
  const float actionsH = actions ? window->StateStorage.GetFloat(heightKey, 0.0f) : 0.0f;
  const float leftW = std::max(40.0f, avail - (actions ? actionsW + 16.0f : 0.0f));  // gap: 16px

  // Page title: 21/600 with -0.3px tracking; subtitle 13px secondary.
  TextStyle title_ = t.type.title;
  title_.color = t.onBgText;
  title_.wrap = true;
  title_.wrapWidth = leftW;
  // The header sits straight on the theme's background (full strength): the
  // on-background ink, with its soft shadow on the dark interface (white text on
  // colour), the subtitle the same ink at 75%.
  title_.shadow = t.dark;
  TextStyle sub{13.0f, 400, t.onBgText, 1.5f, true, leftW, false, 0.0f, title_.shadow};
  sub.opacity = 0.75f;

  // Glow behind the header text (and the actions block), drawn first so the
  // text lands on top. Sizes are measured up front; the actions use last
  // frame's size, like their position.
  {
    const ImVec2 ts = textSize(title, title_.size, title_.weight, leftW);
    float w = ts.x, h = std::max(ts.y, lineBox(title_));
    if (!subtitle.empty()) {
      const ImVec2 ss = textSize(subtitle, sub.size, sub.weight, leftW);
      w = std::max(w, ss.x);
      h += 2.0f + std::max(ss.y, lineBox(sub));
    }
    ImDrawList* dl = window->DrawList;
    legibilityGlow(dl, start, ImVec2(start.x + std::min(w, leftW), start.y + h));
    if (actions && actionsW > 0 && actionsH > 0)
      legibilityGlow(dl, ImVec2(start.x + avail - actionsW, start.y), ImVec2(start.x + avail, start.y + actionsH));
  }

  ImGui::BeginGroup();
  text(title, title_);
  if (!subtitle.empty()) {
    gap(2);
    text(subtitle, sub);
  }
  ImGui::EndGroup();
  float bottom = ImGui::GetItemRectMax().y;

  if (actions) {
    ImGui::SetCursorScreenPos(ImVec2(start.x + avail - actionsW, start.y));
    ImGui::BeginGroup();
    actions();
    ImGui::EndGroup();
    const ImVec2 sz = ImGui::GetItemRectSize();
    // Sub-pixel jitter must not re-trigger frames.
    if (std::fabs(sz.x - actionsW) > 0.5f || std::fabs(sz.y - actionsH) > 0.5f) {
      window->StateStorage.SetFloat(widthKey, sz.x);
      window->StateStorage.SetFloat(heightKey, sz.y);
      requestRedraw();
    }
    bottom = std::max(bottom, ImGui::GetItemRectMax().y);
  }
  ImGui::PopID();
  // margin-bottom: 20px
  ImGui::SetCursorScreenPos(ImVec2(start.x, bottom));
  ImGui::Dummy(ImVec2(fullW, 20.0f));
}

}  // namespace shiba::ui
