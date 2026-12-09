// features/settings/GradientPicker.tsx + GradientPicker.css + ThemeSwatchPreview,
// and the small shared pieces of the Settings page (Settings.css).
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "../../accounts/styled_controls.hpp"
#include "../../widgets/util.hpp"
#include "settings_parts.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/ui/backgrounds.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::settings {

// ---- Settings.css pieces --------------------------------------------------------

void sectionTitle(IconId icon, float iconSize, const std::string& title) {
  const Tokens& t = tokens();
  const TextStyle& ts = t.type.heading;
  const float lh = lineBox(ts);
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawIcon(dl, icon, ImVec2(p.x, std::round(p.y + (lh - iconSize) * 0.5f)), iconSize, detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.5f : 0.0f));
  drawText(dl, ImVec2(p.x + iconSize + space::x2, p.y), title, ts);
  ImGui::Dummy(ImVec2(iconSize + space::x2 + textSize(title, ts).x, lh));
}

void sectionDescription(const std::string& s) {
  gap(space::x1);
  TextStyle ts = tokens().type.secondary;
  ts.wrap = true;
  ts.wrapWidth = std::min(520.0f, ImGui::GetContentRegionAvail().x);
  text(s, ts);
  gap(18);
}

void sectionLabel(const std::string& s) {
  text(s, tokens().type.subheading);
  gap(10);
}

void statusLine(const std::string& s, ImU32 color) {
  gap(space::x3);
  TextStyle ts = tokens().type.secondary;
  ts.wrap = true;
  if (color) ts.color = color;
  text(s, ts);
}

bool toggleRow(const char* id, const std::string& label, bool on, bool interactive) {
  const Tokens& t = tokens();
  const float w = std::min(320.0f, ImGui::GetContentRegionAvail().x);
  // The label shrinks and wraps beside the fixed 40px switch (flex, space-between).
  const float labelW = std::max(1.0f, w - 8 - 40);
  TextStyle ls = t.type.bodyStrong;
  ls.wrap = true;
  ls.wrapWidth = labelW;
  const float labelH = textSize(label, ls.size, ls.weight, labelW).y;
  const float lines = std::max(1.0f, std::round(labelH / imguiSize(font(ls.weight), ls.size)));
  const float textH = lines * lineBox(ls);
  const float h = std::max(24.0f, textH) + 20.0f;  // padding 10px 4px
  const ImVec2 p = ImGui::GetCursorScreenPos();
  bool clicked = false;
  accounts::BoxState s{};
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID gid = window->GetID(id);
  if (interactive) {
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
    ImGui::SetCursorScreenPos(ImVec2(p.x + 4, std::round(p.y + (h - textH) * 0.5f)));
    text(label, ls);
    win->ContentRegionRect.Max.x = savedMax;
    win->WorkRect.Max.x = savedWork;
    ImGui::SetCursorScreenPos(after);
  }
  // The switch (DESIGN.md "toggle"): 40x24, sunken track, accent-sheen fill when
  // on, white knob that stretches a little while pressed.
  const ImVec2 smin(p.x + w - 4 - 40, std::round(p.y + (h - 24) * 0.5f)), smax(smin.x + 40, smin.y + 24);
  const float onT = tween(detail::subId(gid, "on"), on ? 1.0f : 0.0f, 160, Ease::Ease);
  const float knobT = tween(detail::subId(gid, "knob"), on ? 1.0f : 0.0f, 180, Ease::Spring);
  const detail::Interaction in = detail::interaction(gid, s.hovered, s.held);
  const float r = 12.0f;
  dl->AddRectFilled(smin, smax, t.fillPressed, r);
  if (in.hover > 0) dl->AddRectFilled(smin, smax, withAlpha(t.fillHover, in.hover), r);
  if (onT > 0) fillAccentSheen(dl, smin, smax, r, onT);
  dl->AddRect(smin, smax, withAlpha(t.inputBorder, 1.0f - 0.6f * onT), r, 1.0f);
  const float knob = 20.0f, inset = 2.0f, stretch = 3.0f * in.press;
  const float travel = 40.0f - knob - 2 * inset - stretch;
  const ImVec2 kmin(smin.x + inset + travel * knobT, smin.y + inset), kmax(kmin.x + knob + stretch, kmin.y + knob);
  drawShadow(dl, kmin, kmax, knob * 0.5f, t.glassShadowNear);
  drawShadow(dl, kmin, kmax, knob * 0.5f, Shadow{1.0f, 3.0f, withAlpha(t.glassShadowFar.color, 1.6f)});
  // The knob is white on every theme (a light control on the track).
  dl->AddRectFilled(kmin, kmax, t.controlBgHover | IM_COL32_A_MASK, knob * 0.5f);
  return clicked;
}

void filterVertexColors(ImDrawList* dl, int vtxStart, ImU32 (*fn)(ImU32)) {
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].col = fn(dl->VtxBuffer[i].col);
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
  text(label, t.type.subheading);
  gap(10);
  const float availW = ImGui::GetContentRegionAvail().x;
  const int cols = 5;
  const float colGap = 10.0f;
  const float cw = (availW - colGap * (cols - 1)) / cols;
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const auto& unlocked = app().unlockedAchievementIds;
  TextStyle nameSt = t.type.caption;
  nameSt.weight = 550;
  nameSt.lineHeight = 1.25f;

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
      const float nameH = textSize(displayName(g.name), nameSt.size, nameSt.weight, cw).y;
      const float lines = std::max(1.0f, std::round(nameH / imguiSize(font(nameSt.weight), nameSt.size)));
      rowH = std::max(rowH, sh + 6 + lines * lineBox(nameSt));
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
      // Swatch (DESIGN.md: hairline, soft shadow, radius 10, selected = accent ring
      // + focus ring). The painted art is clipped to the rounded box for real, so
      // the glass card shows around the corners.
      const float r = t.radiusMd;
      const int vtx0 = dl->VtxBuffer.Size;
      drawGlassShadow(dl, min, max, r, isUnlocked ? 0.6f + 0.4f * std::max(hoverT, isActive ? 1.0f : 0.0f) : 0.4f, hoverT);
      const accounts::ClipMark mark = accounts::clipMark(dl);
      const int vtxFill = dl->VtxBuffer.Size;
      drawThemeSwatch(dl, min, max, g);
      if (hasPreview) paintThemePreview(g.id, dl, min, max);
      drawThemeGrade(dl, min, max, g, 1.4f);
      if (!isUnlocked) filterVertexColors(dl, vtxFill, lockedFilter);
      if (!isUnlocked) dl->AddRectFilled(min, max, setAlpha(t.scrim, 0.18f));
      accounts::clipToRoundedRect(dl, mark, min, max, r);
      // Inner top highlight + hairline edge so light swatches still read on light glass.
      drawInnerHighlight(dl, min, max, r, t.glassHighlight);
      dl->AddRect(min, max, isActive ? setAlpha(t.accentText, 0.9f) : t.border, r, isActive ? 2.0f : 1.0f);
      if (isActive)
        dl->AddRect(ImVec2(min.x - 1.5f, min.y - 1.5f), ImVec2(max.x + 1.5f, max.y + 1.5f), t.focusRing, r + 1.5f, 3.0f);
      if (isEffect) {
        // .gradient-swatch__live: "Animated" pill, top-left 4px (over the art).
        const char* live = "Animated";
        TextStyle ls = t.type.label;
        ls.size = 8.0f;
        ls.letterSpacing = 0.4f;
        ls.lineHeight = 1.5f;
        ls.color = setAlpha(t.dark ? t.textPrimary : t.glassHighlight, 1.0f);
        const float tw = textSize(live, ls).x;
        const ImVec2 lmin(min.x + 4, min.y + 4), lmax(std::round(lmin.x + 6 + 5 + 4 + tw + 6), lmin.y + 4 + lineBox(ls));
        dl->AddRectFilled(lmin, lmax, setAlpha(t.scrim, 0.42f), (lmax.y - lmin.y) * 0.5f);
        dl->AddCircleFilled(ImVec2(lmin.x + 6 + 2.5f, (lmin.y + lmax.y) * 0.5f), 2.5f, t.dark ? t.success : mix(t.success, t.glassHighlight | IM_COL32_A_MASK, 0.35f));
        drawText(dl, ImVec2(lmin.x + 6 + 5 + 4, lmin.y + 2), live, ls);
      }
      if (isActive) {
        // Selected: an accent dot with a check, top-right.
        const ImVec2 c(max.x - 4 - 8, min.y + 4 + 8);
        dl->AddCircleFilled(c, 9.0f, setAlpha(t.glassHighlight, 0.9f), 24);
        dl->AddCircleFilled(c, 8.0f, t.accent, 24);
        drawIcon(dl, IconId::Check, ImVec2(c.x - 5.5f, c.y - 5.5f), 11.0f, t.accentContrast);
      }
      if (!isUnlocked) {
        const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        dl->AddCircleFilled(c, 13.0f, setAlpha(t.scrim, 0.45f), 24);
        drawIcon(dl, IconId::Lock, ImVec2(c.x - 7, c.y - 7), 14.0f, setAlpha(t.glassHighlight, 1.0f));
      }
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

  // .gradient-swatch__tooltip: a raised-glass bubble above the swatch.
  if (tip.show) {
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    TextStyle ts = t.type.caption;
    ts.color = t.textPrimary;
    ts.weight = 500;
    const float lh = lineBox(ts);
    const float maxW = 180.0f - 20;
    // Manual wrap, centred.
    std::vector<std::string> out;
    std::string line, word;
    const std::string& remaining = tip.text;
    for (size_t i = 0; i <= remaining.size(); ++i) {
      if (i == remaining.size() || remaining[i] == ' ') {
        const std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && textSize(cand, ts).x > maxW) {
          out.push_back(line);
          line = word;
        } else {
          line = cand;
        }
        word.clear();
      } else {
        word += remaining[i];
      }
    }
    if (!line.empty()) out.push_back(line);
    float tw = 0;
    for (const auto& l : out) tw = std::max(tw, textSize(l, ts).x);
    const float bw = std::round(tw + 20), bh = std::round(out.size() * lh + 12);
    const ImVec2 bmax(std::round(tip.anchor.x + bw * 0.5f), std::round(tip.anchor.y - 8)), bmin(bmax.x - bw, bmax.y - bh);
    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = t.radiusSm;
    gs.elevation = 0.5f;
    glassPanel(fg, bmin, bmax, gs);
    float ly = bmin.y + 6;
    for (const auto& l : out) {
      const float lw = textSize(l, ts).x;
      drawText(fg, ImVec2(std::round((bmin.x + bmax.x - lw) * 0.5f), ly), l, ts);
      ly += lh;
    }
  }
  ImGui::PopID();
}

}  // namespace shiba::ui::settings
