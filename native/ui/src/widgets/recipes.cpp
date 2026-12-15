#include "shiba/ui/widgets/recipes.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/card.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

ImU32 toneColor(Tone tone) {
  const Tokens& t = tokens();
  switch (tone) {
    case Tone::Accent: return t.accentSoftText;  // on accentSoft
    case Tone::Success: return t.success;
    case Tone::Warning: return t.warning;
    case Tone::Danger: return t.danger;
    case Tone::Neutral: break;
  }
  return t.textSecondary;
}

ImU32 toneFill(Tone tone) {
  const Tokens& t = tokens();
  switch (tone) {
    case Tone::Accent: return t.accentSoft;
    case Tone::Success: return t.successSoft;
    case Tone::Warning: return t.warningSoft;
    case Tone::Danger: return t.dangerSoft;
    case Tone::Neutral: break;
  }
  return t.fillSubtle;
}

}  // namespace

void sectionHeader(const std::string& title, const std::string& meta, const std::function<void()>& actions) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const Tokens& t = tokens();
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  ImGui::PushID(title.c_str());
  const ImGuiID wKey = ImGui::GetID("##actions-w");
  const ImGuiID hKey = ImGui::GetID("##actions-h");
  const float actionsW = actions ? window->StateStorage.GetFloat(wKey, 0.0f) : 0.0f;
  const float actionsH = actions ? window->StateStorage.GetFloat(hKey, 0.0f) : 0.0f;
  const TextStyle& hs = t.type.heading;
  const float rowH = std::max(lineBox(hs), actionsH);
  const float y = start.y + (rowH - lineBox(hs)) * 0.5f;
  const float maxW = avail - (actions ? actionsW + 12.0f : 0.0f);
  const std::string shown = ellipsize(title, maxW, hs);
  const float tw = drawText(window->DrawList, ImVec2(start.x, y), shown, hs);
  if (!meta.empty()) {
    TextStyle ms = t.type.caption;
    ms.lineHeight = lineBox(hs) / ms.size;
    drawText(window->DrawList, ImVec2(start.x + tw + 8.0f, y), ellipsize(meta, std::max(0.0f, maxW - tw - 8.0f), ms), ms);
  }
  float bottom = start.y + rowH;
  if (actions) {
    ImGui::SetCursorScreenPos(ImVec2(start.x + avail - actionsW, start.y));
    ImGui::BeginGroup();
    actions();
    ImGui::EndGroup();
    const float w = ImGui::GetItemRectSize().x, h = ImGui::GetItemRectSize().y;
    if (std::fabs(w - actionsW) > 0.5f || std::fabs(h - actionsH) > 0.5f) {
      window->StateStorage.SetFloat(wKey, w);
      window->StateStorage.SetFloat(hKey, h);
      requestRedraw();
    }
    bottom = std::max(bottom, ImGui::GetItemRectMax().y);
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, bottom - start.y + 10.0f));
}

void sectionLabel(const std::string& label) {
  text(label, tokens().type.label);
  gap(8);
}

void divider(float margin) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  gap(margin);
  const ImVec2 p = window->DC.CursorPos;
  const float w = ImGui::GetContentRegionAvail().x;
  window->DrawList->AddLine(ImVec2(p.x, p.y + 0.5f), ImVec2(p.x + w, p.y + 0.5f), tokens().hairline);
  ImGui::Dummy(ImVec2(w, 1.0f));
  gap(margin);
}

float chipWidth(const std::string& label, bool selected, bool hasIcon) {
  return textSize(label, 12.5f, 500).x + 2 * 10.0f + (hasIcon ? 13.0f + 5.0f : 0.0f);
}

bool chip(const char* idStr, const std::string& label, bool selected, std::optional<IconId> icon) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const TextStyle ts{12.5f, 500, 0, 1.4f};
  const float h = 24.0f, padX = 10.0f, iconSz = 13.0f;
  const float tw = textSize(label, ts.size, ts.weight).x;
  const float w = tw + 2 * padX + (icon ? iconSz + 5.0f : 0.0f);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const detail::Interaction in = detail::interaction(id, hovered, held);
  const float selT = tween(detail::subId(id, "sel"), selected ? 1.0f : 0.0f, 160, Ease::Ease);
  ImDrawList* dl = window->DrawList;
  const float r = t.radiusSm;
  if (in.hover > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillHover, in.hover), r);
  if (selT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.accentSoft, selT), r);
  if (in.press > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, in.press), r);
  dl->AddRect(bb.Min, bb.Max, detail::lerpColor(t.border, setAlpha(t.accent, 0.45f), selT), r, 1.0f);
  const ImU32 col = detail::lerpColor(detail::lerpColor(t.textSecondary, t.textPrimary, in.hover), t.accentSoftText, selT);
  float x = bb.Min.x + padX;
  if (icon) {
    drawIcon(dl, *icon, ImVec2(x, bb.Min.y + (h - iconSz) * 0.5f), iconSz, col);
    x += iconSz + 5.0f;
  }
  TextStyle s = ts;
  s.color = col;
  drawText(dl, ImVec2(x, std::round(bb.Min.y + (h - lineBox(ts)) * 0.5f)), label, s);
  return pressed;
}

float badgeWidth(const std::string& label) {
  TextStyle ts{11.0f, 500, 0, 1.3f};
  return textSize(label, ts).x + 12.0f;
}

void badge(const std::string& label, Tone tone) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const Tokens& t = tokens();
  TextStyle ts{11.0f, 500, toneColor(tone), 1.3f};
  const float h = 18.0f;
  const float w = badgeWidth(label);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, 0);
  window->DrawList->AddRectFilled(bb.Min, bb.Max, toneFill(tone), t.radiusXs);
  drawText(window->DrawList, ImVec2(bb.Min.x + 6.0f, std::round(bb.Min.y + (h - lineBox(ts)) * 0.5f)), label, ts);
}

void statTile(const char* id, const std::string& value, const std::string& label, std::optional<IconId> icon, float width) {
  const Tokens& t = tokens();
  CardOptions co;
  co.padding = ImVec2(16.0f, 14.0f);
  co.width = width;
  co.lift = false;
  beginCard(id, co);
  if (icon) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImVec2 p = window->DC.CursorPos;
    window->DrawList->AddRectFilled(p, ImVec2(p.x + 26, p.y + 26), t.fillSubtle, t.radiusSm);
    window->DrawList->AddRect(p, ImVec2(p.x + 26, p.y + 26), t.hairline, t.radiusSm);
    drawIcon(window->DrawList, *icon, ImVec2(p.x + 5, p.y + 5), 16.0f, t.textSecondary);
    ImGui::Dummy(ImVec2(26, 26));
    gap(10);
  }
  text(value, t.type.stat);
  gap(2);
  text(label, t.type.secondary);
  endCard();
}

bool listRow(const char* idStr, const ListRowOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float h = o.height > 0 ? o.height : (o.subtitle.empty() ? 32.0f : 44.0f);
  const float w = ImGui::GetContentRegionAvail().x;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const detail::Interaction in = detail::interaction(id, hovered, held);
  ImDrawList* dl = window->DrawList;
  const float r = t.radiusMd;
  if (o.selected) dl->AddRectFilled(bb.Min, bb.Max, t.fillActive, r);
  if (in.hover > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillHover, in.hover), r);
  if (in.press > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, in.press), r);
  float x = bb.Min.x + 8.0f;
  if (o.icon) {
    const float s = 26.0f;
    const ImVec2 im(x, std::round(bb.Min.y + (h - s) * 0.5f));
    dl->AddRectFilled(im, ImVec2(im.x + s, im.y + s), o.iconColor ? setAlpha(o.iconColor, 0.16f) : t.fillSubtle, t.radiusSm);
    if (!o.iconColor) dl->AddRect(im, ImVec2(im.x + s, im.y + s), t.hairline, t.radiusSm);
    drawIcon(dl, *o.icon, ImVec2(im.x + 5, im.y + 5), 16.0f, o.iconColor ? o.iconColor : t.textSecondary);
    x += s + 10.0f;
  } else {
    x += 4.0f;
  }
  float right = bb.Max.x - 10.0f;
  if (o.chevron) {
    const int v0 = dl->VtxBuffer.Size;
    const ImVec2 cp(right - 14.0f, bb.Min.y + (h - 14.0f) * 0.5f);
    drawIcon(dl, IconId::ChevronDown, cp, 14.0f, t.textTertiary);
    rotateVertices(dl, v0, ImVec2(cp.x + 7, cp.y + 7), -IM_PI * 0.5f);
    right -= 14.0f + 8.0f;
  }
  if (!o.trailing.empty()) {
    TextStyle ts = t.type.secondary;
    ts.tabular = true;
    const float tw = textSize(o.trailing, ts).x;
    drawText(dl, ImVec2(right - tw, bb.Min.y + (h - lineBox(ts)) * 0.5f), o.trailing, ts);
    right -= tw + 12.0f;
  }
  const TextStyle& title = t.type.subheading;
  if (o.subtitle.empty()) {
    drawText(dl, ImVec2(x, bb.Min.y + (h - lineBox(title)) * 0.5f), ellipsize(o.title, right - x, title), title);
  } else {
    const TextStyle& sub = t.type.caption;
    const float total = lineBox(title) + lineBox(sub);
    const float y = bb.Min.y + (h - total) * 0.5f;
    drawText(dl, ImVec2(x, y), ellipsize(o.title, right - x, title), title);
    drawText(dl, ImVec2(x, y + lineBox(title)), ellipsize(o.subtitle, right - x, sub), sub);
  }
  return pressed;
}

}  // namespace shiba::ui
