// features/settings/GradientPicker.tsx + GradientPicker.css + ThemeSwatchPreview,
// and the small shared pieces of the Settings page (Settings.css).
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "../../accounts/styled_controls.hpp"
#include "../../widgets/util.hpp"
#include "settings_parts.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::settings {

// ---- Settings.css pieces --------------------------------------------------------

void sectionTitle(IconId icon, float iconSize, const std::string& title) {
  const Tokens& t = tokens();
  const TextStyle ts{14.5f, 650, t.textPrimary, 1.5f};
  const float lh = lineBox(ts);
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawIcon(dl, icon, ImVec2(p.x, p.y + (lh - iconSize) * 0.5f), iconSize, t.accent);
  drawText(dl, ImVec2(p.x + iconSize + 8, p.y), title, ts);
  ImGui::Dummy(ImVec2(iconSize + 8 + textSize(title, 14.5f, 650).x, lh));
}

void sectionDescription(const std::string& s) {
  gap(4);
  TextStyle ts{13.0f, 400, tokens().textSecondary, 1.5f, true};
  ts.wrapWidth = std::min(520.0f, ImGui::GetContentRegionAvail().x);
  text(s, ts);
  gap(18);
}

void sectionLabel(const std::string& s) {
  text(s, TextStyle{13.0f, 600, tokens().textPrimary, 1.5f});
  gap(10);
}

void statusLine(const std::string& s, ImU32 color) {
  gap(12);
  text(s, TextStyle{12.5f, 400, color ? color : tokens().textSecondary, 1.5f, true});
}

bool toggleRow(const char* id, const std::string& label, bool on, bool interactive) {
  const Tokens& t = tokens();
  const float w = std::min(320.0f, ImGui::GetContentRegionAvail().x);
  // The label shrinks and wraps beside the fixed 40px switch (flex, space-between).
  const float labelW = std::max(1.0f, w - 8 - 40);
  TextStyle ls{13.0f, 550, t.textPrimary, 1.5f, true};
  ls.wrapWidth = labelW;
  const float labelH = textSize(label, 13.0f, 550, labelW).y;
  const float lines = std::max(1.0f, std::round(labelH / imguiSize(font(550), 13.0f)));
  const float textH = lines * lineBox(ls);
  const float h = std::max(24.0f, textH) + 20.0f;  // padding 10px 4px
  const ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = false;
  if (interactive) {
    accounts::BoxState s{};
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID gid = window->GetID(id);
    const ImRect bb(p, ImVec2(p.x + w, p.y + h));
    ImGui::ItemSize(bb);
    if (ImGui::ItemAdd(bb, gid)) {
      clicked = ImGui::ButtonBehavior(bb, gid, &s.hovered, &s.held);
      if (s.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
  } else {
    ImGui::Dummy(ImVec2(w, h));
  }
  const ImVec2 after = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  {
    // Lay the wrapped label out at its place, then restore the cursor.
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    const float savedMax = win->ContentRegionRect.Max.x, savedWork = win->WorkRect.Max.x;
    win->ContentRegionRect.Max.x = win->WorkRect.Max.x = p.x + 4 + labelW;
    ImGui::SetCursorScreenPos(ImVec2(p.x + 4, p.y + (h - textH) * 0.5f));
    text(label, ls);
    win->ContentRegionRect.Max.x = savedMax;
    win->WorkRect.Max.x = savedWork;
    ImGui::SetCursorScreenPos(after);
  }
  const ImVec2 smin(p.x + w - 4 - 40, p.y + (h - 24) * 0.5f), smax(smin.x + 40, smin.y + 24);
  const ImGuiID aid = ImGui::GetID(id);
  const float onT = tween(aid + 11, on ? 1.0f : 0.0f, 140, Ease::Ease);
  const float knobT = tween(aid + 12, on ? 1.0f : 0.0f, 160, Ease::Spring);
  dl->AddRectFilled(smin, smax, t.surfaceSunken, 12.0f);
  dl->AddRect(smin, smax, withAlpha(t.border, 1.0f - onT), 12.0f, 1.0f);
  if (onT > 0) accounts::fillGradient(dl, smin, smax, 12.0f, 135.0f, withAlpha(t.accent, onT), withAlpha(t.accent2, onT));
  const ImVec2 kmin(smin.x + 1 + 2 + 16.0f * knobT, smin.y + 1 + 2), kmax(kmin.x + 18, kmin.y + 18);
  drawShadow(dl, kmin, kmax, 9.0f, t.shadowSm);
  dl->AddRectFilled(kmin, kmax, detail::lerpColor(t.surface, IM_COL32_WHITE, onT), 9.0f);
  return clicked;
}

void filterVertexColors(ImDrawList* dl, int vtxStart, ImU32 (*fn)(ImU32)) {
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].col = fn(dl->VtxBuffer[i].col);
}

void maskCorners(ImDrawList* dl, ImVec2 min, ImVec2 max, float r, ImU32 bg) {
  // A thick rounded stroke whose inner edge is [min, max] with radius r covers
  // the square corners. ImGui 1.92.8 strokes AddRect inside the given box.
  const float th = r * 0.42f + 1.0f;
  dl->AddRect(ImVec2(min.x - th, min.y - th), ImVec2(max.x + th, max.y + th), bg, r + th, th);
}

// ---- GradientPicker ------------------------------------------------------------

namespace {

std::string unlockHint(const Gradient& g) {
  for (const auto& d : core::achievementDefs())
    if (d.id == g.unlockedBy) return "Unlock by earning \"" + d.title + "\"";
  return "Locked";
}

// filter: grayscale(.7) brightness(.85)
ImU32 lockedFilter(ImU32 c) {
  const float r = static_cast<float>((c >> IM_COL32_R_SHIFT) & 0xFF), g = static_cast<float>((c >> IM_COL32_G_SHIFT) & 0xFF),
              b = static_cast<float>((c >> IM_COL32_B_SHIFT) & 0xFF);
  const int a = static_cast<int>((c >> IM_COL32_A_SHIFT) & 0xFF);
  const float s = 0.7f;
  // CSS grayscale(s) matrix
  const float nr = (0.2126f + 0.7874f * (1 - s)) * r + (0.7152f - 0.7152f * (1 - s)) * g + (0.0722f - 0.0722f * (1 - s)) * b;
  const float ng = (0.2126f - 0.2126f * (1 - s)) * r + (0.7152f + 0.2848f * (1 - s)) * g + (0.0722f - 0.0722f * (1 - s)) * b;
  const float nb = (0.2126f - 0.2126f * (1 - s)) * r + (0.7152f - 0.7152f * (1 - s)) * g + (0.0722f + 0.9278f * (1 - s)) * b;
  auto cl = [](float v) { return static_cast<int>(std::clamp(v * 0.85f, 0.0f, 255.0f)); };
  return IM_COL32(cl(nr), cl(ng), cl(nb), a);
}

// Every effect theme's name ends in a motif emoji; the caption keeps the text part
// (no colour-emoji font in the native build).
std::string displayName(const std::string& name) {
  // Drop trailing non-ASCII symbols (emoji, variation selectors, ZWJ) and spaces.
  std::string out = name;
  while (!out.empty()) {
    size_t start = out.size() - 1;
    while (start > 0 && (static_cast<unsigned char>(out[start]) & 0xC0) == 0x80) --start;
    const unsigned char lead = static_cast<unsigned char>(out[start]);
    if (lead == ' ' || lead >= 0xE2) out.erase(start);  // U+2000 and up: symbols, dingbats, emoji
    else break;
  }
  return out.empty() ? name : out;
}

}  // namespace

void gradientPicker(const char* idStr, const std::string& label, const std::string& value,
                    const std::vector<const Gradient*>& options, const std::function<void(const std::string&)>& onChange) {
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  // .gradient-picker__label
  text(label, TextStyle{13.0f, 600, t.textPrimary, 1.5f});
  gap(10);
  const float availW = ImGui::GetContentRegionAvail().x;
  const int cols = 5;
  const float colGap = 10.0f;
  const float cw = (availW - colGap * (cols - 1)) / cols;
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const auto& unlocked = app().unlockedAchievementIds;
  const TextStyle nameSt{12.0f, 600, t.textPrimary, 1.25f};

  struct Tip {
    bool show = false;
    ImVec2 anchor;
    std::string text;
  } tip;

  float y = origin.y;
  for (size_t rowStart = 0; rowStart < options.size(); rowStart += cols) {
    float rowH = 0;
    for (size_t i = rowStart; i < std::min(options.size(), rowStart + cols); ++i) {
      const Gradient& g = *options[i];
      const bool isEffect = g.kind == ThemeKind::Effect;
      const float sh = isEffect ? 68.0f : 60.0f;
      const float nameH = textSize(displayName(g.name), 12.0f, 600, cw).y;
      const float lines = std::max(1.0f, std::round(nameH / imguiSize(font(600), 12.0f)));
      rowH = std::max(rowH, sh + 6 + lines * 12.0f * 1.25f);
    }
    for (size_t i = rowStart; i < std::min(options.size(), rowStart + cols); ++i) {
      const Gradient& g = *options[i];
      const int col = static_cast<int>(i - rowStart);
      const bool isActive = g.id == value;
      const bool isUnlocked = isGradientUnlocked(g, unlocked);
      const bool isEffect = g.kind == ThemeKind::Effect;
      const bool hasPreview = hasThemePreview(g.id);
      const float sh = isEffect ? 68.0f : 60.0f;
      const ImVec2 p(origin.x + col * (cw + colGap), y);
      ImGui::SetCursorScreenPos(p);
      ImGui::PushID(static_cast<int>(i));
      accounts::BoxState s = accounts::boxButton("##swatch", ImVec2(cw, sh));
      const ImGuiID hid = ImGui::GetID("##swatch");
      ImGui::PopID();
      if (!isUnlocked) {
        if (s.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_NotAllowed);
      }
      // :hover translateY(-2px) scale(1.02); locked swatches stay put.
      const float hoverT = tween(hid, s.hovered && isUnlocked ? 1.0f : 0.0f, 140, Ease::Ease);
      const ImVec2 min = p, max(p.x + cw, p.y + sh);
      const float r = t.radiusLg;
      const bool raised = hoverT > 0 || isActive;
      const int vtx0 = dl->VtxBuffer.Size;
      if (raised) {
        Shadow md = t.shadowMd;
        md.color = withAlpha(md.color, isActive ? 1.0f : hoverT);
        drawShadow(dl, min, max, r, md);
      } else {
        drawShadow(dl, min, max, r, t.shadowSm);
      }
      const int vtxFill = dl->VtxBuffer.Size;
      drawBackground(dl, min, max, g.background);
      if (hasPreview) paintThemePreview(g.id, dl, min, max);
      if (!isUnlocked) filterVertexColors(dl, vtxFill, lockedFilter);
      if (!isUnlocked) dl->AddRectFilled(min, max, rgba(0, 0, 0, 0.18f));
      maskCorners(dl, min, max, r, t.surface);
      if (isActive) dl->AddRect(min, max, t.textPrimary, r, 2.0f);  // border: 2px (stroked inside)
      if (isEffect) {
        // .gradient-swatch__live: "Animated" pill, top-left 4px.
        const char* live = "ANIMATED";
        const float tw = textSize(live, 8.0f, 700).x + 0.32f * 8;
        const ImVec2 lmin(min.x + 4, min.y + 4), lmax(lmin.x + 6 + 5 + 4 + tw + 6, lmin.y + 4 + 8 * 1.5f);
        dl->AddRectFilled(lmin, lmax, rgba(0, 0, 0, 0.38f), 999.0f);
        dl->AddCircleFilled(ImVec2(lmin.x + 6 + 2.5f, (lmin.y + lmax.y) * 0.5f), 2.5f, hex("#4ade80"));
        drawText(dl, ImVec2(lmin.x + 6 + 5 + 4, lmin.y + 2), live, TextStyle{8.0f, 700, IM_COL32_WHITE, 1.5f});
      }
      if (isActive) {
        const ImVec2 c(max.x - 4 - 8, min.y + 4 + 8);
        dl->AddCircleFilled(c, 8.0f, rgba(255, 255, 255, 0.9f));
        drawIcon(dl, IconId::Check, ImVec2(c.x - 6, c.y - 6), 12.0f, hex("#17171a"));
      }
      if (!isUnlocked) drawIcon(dl, IconId::Lock, ImVec2((min.x + max.x) * 0.5f - 8, (min.y + max.y) * 0.5f - 8), 16.0f,
                                rgba(255, 255, 255, 0.9f));
      if (hoverT > 0) {
        const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        const float sc = 1.0f + 0.02f * hoverT;
        scaleVertices(dl, vtx0, c, ImVec2(sc, sc));
        translateVertices(dl, vtx0, ImVec2(0, -2.0f * hoverT));
      }
      // Caption under the swatch.
      TextStyle ns = nameSt;
      ns.color = isUnlocked ? t.textPrimary : t.textTertiary;
      ns.wrap = true;
      ns.wrapWidth = cw;
      ns.align = 0.5f;
      ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + sh + 6));
      ImGuiWindow* win = ImGui::GetCurrentWindow();
      const float saved = win->ContentRegionRect.Max.x, savedW = win->WorkRect.Max.x;
      win->ContentRegionRect.Max.x = win->WorkRect.Max.x = p.x + cw;
      text(displayName(g.name), ns);
      win->ContentRegionRect.Max.x = saved;
      win->WorkRect.Max.x = savedW;

      if (s.clicked && isUnlocked) onChange(g.id);
      if (!isUnlocked && s.hovered) {
        tip.show = true;
        tip.anchor = ImVec2((min.x + max.x) * 0.5f, min.y);
        tip.text = unlockHint(g);
      }
    }
    y += rowH + colGap;
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(availW, y - colGap - origin.y));
  gap(20);  // .gradient-picker margin-bottom

  // .gradient-swatch__tooltip: dark bubble above the swatch, arrow down.
  if (tip.show) {
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    const TextStyle ts{11.0f, 550, IM_COL32_WHITE, 1.4f};
    const float tw = std::min(180.0f - 20, textSize(tip.text, 11.0f, 550).x);
    const ImVec2 tsz = textSize(tip.text, 11.0f, 550, tw);
    const float lines = std::max(1.0f, std::round(tsz.y / imguiSize(font(550), 11.0f)));
    const float bw = tw + 20, bh = lines * 11.0f * 1.4f + 12;
    const ImVec2 bmax(tip.anchor.x + bw * 0.5f, tip.anchor.y - 8), bmin(tip.anchor.x - bw * 0.5f, bmax.y - bh);
    drawShadow(fg, bmin, bmax, 8.0f, t.shadowMd);
    fg->AddRectFilled(bmin, bmax, hex("#17171a"), 8.0f);
    fg->AddTriangleFilled(ImVec2(tip.anchor.x - 5, bmax.y), ImVec2(tip.anchor.x + 5, bmax.y), ImVec2(tip.anchor.x, bmax.y + 5),
                          hex("#17171a"));
    float ly = bmin.y + 6;
    // Manual wrap, centred.
    std::string remaining = tip.text, line;
    std::vector<std::string> out;
    std::string word;
    auto flush = [&] {
      if (!line.empty()) out.push_back(line);
      line.clear();
    };
    for (size_t i = 0; i <= remaining.size(); ++i) {
      if (i == remaining.size() || remaining[i] == ' ') {
        const std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && textSize(cand, 11.0f, 550).x > tw) {
          flush();
          line = word;
        } else {
          line = cand;
        }
        word.clear();
      } else {
        word += remaining[i];
      }
    }
    flush();
    for (const auto& l : out) {
      const float lw = textSize(l, 11.0f, 550).x;
      drawText(fg, ImVec2(tip.anchor.x - lw * 0.5f, ly), l, ts);
      ly += 11.0f * 1.4f;
    }
  }
  ImGui::PopID();
}

}  // namespace shiba::ui::settings
