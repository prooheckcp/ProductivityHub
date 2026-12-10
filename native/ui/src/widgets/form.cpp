#include "shiba/ui/widgets/form.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/icon_select.hpp"
#include "util.hpp"

namespace shiba::ui {

void formLabel(const std::string& label) {
  text(label, TextStyle{12.0f, 500, tokens().textSecondary, 1.45f});
  gap(6);
}

bool textInput(const char* idStr, std::string* value, const TextInputOptions& o) {
  const Tokens& t = tokens();
  const ImGuiID id = ImGui::GetID(idStr);
  const bool focused = ImGui::GetActiveID() == id;
  const bool hoveredBefore = GImGui->HoveredIdPreviousFrame == id;
  pushFont(o.fontSize, o.fontWeight);
  // Single line: a 30px control (1px border, text centred); multiline: 8px padding.
  const float glyph = glyphBoxHeight(o.fontSize, o.fontWeight);
  const float padY = o.multiline ? 8.0f + (o.fontSize * 1.5f - glyph) * 0.5f : std::max(4.0f, (t.controlH - 2.0f - glyph) * 0.5f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, t.radiusMd);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  const float hoverT = tween(detail::subId(id, "hover"), hoveredBefore || focused ? 1.0f : 0.0f, 140, Ease::Ease);
  ImGui::PushStyleColor(ImGuiCol_Border, focused ? setAlpha(t.accent, 0.85f) : detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT));
  ImGui::PushStyleColor(ImGuiCol_FrameBg, t.inputBg);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, t.textTertiary);  // placeholder
  const float w = o.width > 0 ? o.width : ImGui::GetContentRegionAvail().x;
  ImGuiInputTextFlags flags = o.flags | (o.password ? ImGuiInputTextFlags_Password : 0);
  bool changed;
  if (o.multiline) {
    const float h = o.height > 0 ? o.height : o.fontSize * 1.5f * 3 + 16.0f + 2.0f;
    changed = ImGui::InputTextMultiline(idStr, value, ImVec2(w, h), flags);
  } else {
    ImGui::SetNextItemWidth(w);
    changed = o.placeholder ? ImGui::InputTextWithHint(idStr, o.placeholder, value, flags) : ImGui::InputText(idStr, value, flags);
  }
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(3);
  popFont();
  if (ImGui::IsItemActive() != focused || ImGui::IsItemHovered() != hoveredBefore) requestRedraw();  // border follows hover/focus
  // Focus ring: 2px accent at 40%, just outside the border (eased in).
  const float ringT = tween(detail::subId(id, "ring"), ImGui::IsItemActive() ? 1.0f : 0.0f, 140, Ease::Ease);
  if (ringT > 0) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddRect(ImVec2(min.x - 1.0f, min.y - 1.0f), ImVec2(max.x + 1.0f, max.y + 1.0f), withAlpha(t.focusRing, ringT),
                                        t.radiusMd + 1.0f, 2.0f);
  }
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return changed;
}

bool select(const char* id, int* current, const std::vector<std::string>& items, float width) {
  std::vector<IconOption> opts;
  opts.reserve(items.size());
  for (size_t i = 0; i < items.size(); ++i) opts.push_back(IconOption{std::to_string(i), items[i], nullptr, {}});
  std::string value = std::to_string(*current);
  if (width > 0) ImGui::PushItemWidth(width);
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const float saved = window->ContentRegionRect.Max.x;
  if (width > 0) window->ContentRegionRect.Max.x = window->DC.CursorPos.x + width;
  const bool changed = iconSelect(id, &value, opts);
  window->ContentRegionRect.Max.x = saved;
  if (width > 0) ImGui::PopItemWidth();
  if (changed) *current = std::stoi(value);
  return changed;
}

bool toggle(const char* idStr, bool* on) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + 34, window->DC.CursorPos.y + 20));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (pressed) *on = !*on;
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  ImDrawList* dl = window->DrawList;
  const float onT = tween(id, *on ? 1.0f : 0.0f, 160, Ease::Ease);
  const float knobT = tween(id + 1, *on ? 1.0f : 0.0f, 180, Ease::Spring);
  const detail::Interaction in = detail::interaction(id, hovered, held);
  const float r = (bb.Max.y - bb.Min.y) * 0.5f;
  // Off: a flat track with a hairline; on: the accent.
  dl->AddRectFilled(bb.Min, bb.Max, setAlpha(t.ink, (t.dark ? 0.10f : 0.12f) + 0.04f * in.hover), r);
  if (onT > 0) fillAccentSheen(dl, bb.Min, bb.Max, r, onT);
  dl->AddRect(bb.Min, bb.Max, setAlpha(t.ink, 0.06f * (1.0f - onT)), r, 1.0f);
  // Knob: white, faint shadow; stretches a little while pressed.
  const float knob = 16.0f, inset = 2.0f, stretch = 3.0f * in.press;
  const float travel = (bb.Max.x - bb.Min.x) - knob - 2 * inset - stretch;
  const ImVec2 kmin(bb.Min.x + inset + travel * knobT, bb.Min.y + inset);
  const ImVec2 kmax(kmin.x + knob + stretch, kmin.y + knob);
  drawShadow(dl, kmin, kmax, knob * 0.5f, Shadow{1.0f, 2.0f, rgba(0, 0, 0, 0.25f)});
  dl->AddRectFilled(kmin, kmax, IM_COL32_WHITE, knob * 0.5f);
  return pressed;
}

float segmentedWidth(const std::vector<std::string>& items) {
  float total = 2 * 2.0f;  // track padding
  for (const auto& s : items) total += textSize(s, 12.5f, 500).x + 20.0f;
  return total + 2.0f * static_cast<float>(std::max<size_t>(1, items.size()) - 1);
}

bool segmented(const char* idStr, int* current, const std::vector<std::string>& items) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const TextStyle ts{12.5f, 500, 0, 1.5f};
  constexpr float pad = 2.0f;  // track padding
  const float itemH = 26.0f;   // 30px control
  float total = 2 * pad;
  std::vector<float> widths, xs;
  for (const auto& s : items) {
    xs.push_back(total - pad);
    widths.push_back(textSize(s, ts.size, ts.weight).x + 20.0f);  // padding 0 10px
    total += widths.back();
  }
  total += 2.0f * static_cast<float>(std::max<size_t>(1, items.size()) - 1);  // gap 2px
  for (size_t i = 0; i < xs.size(); ++i) xs[i] += 2.0f * static_cast<float>(i);
  const ImVec2 start = window->DC.CursorPos;
  const ImRect bb(start, ImVec2(start.x + total, start.y + itemH + 2 * pad));
  const ImGuiID id = window->GetID(idStr);
  ImGui::PushID(idStr);
  ImDrawList* dl = window->DrawList;
  // Sunken track.
  // Track: the card surface under the inset, so it reads on the theme background too.
  dl->AddRectFilled(bb.Min, bb.Max, t.glassTint, t.radiusMd);
  dl->AddRectFilled(bb.Min, bb.Max, t.inputBg, t.radiusMd);
  dl->AddRect(bb.Min, bb.Max, t.inputBorder, t.radiusMd, 1.0f);
  // The selected segment: a flat lighter fill with a hairline, sliding (180ms).
  const float pr = t.radiusMd - pad;
  if (*current >= 0 && *current < static_cast<int>(items.size())) {
    const float px = tween(detail::subId(id, "x"), xs[*current], 180, Ease::Spring);
    const float pw = tween(detail::subId(id, "w"), widths[*current], 180, Ease::Spring);
    const ImVec2 pmin(start.x + pad + px, start.y + pad), pmax(pmin.x + pw, pmin.y + itemH);
    dl->AddRectFilled(pmin, pmax, t.controlBgHover, pr);
    dl->AddRect(pmin, pmax, t.inputBorder, pr, 1.0f);
  }
  bool changed = false;
  for (size_t i = 0; i < items.size(); ++i) {
    const float x = start.x + pad + xs[i];
    ImGui::SetCursorScreenPos(ImVec2(x, start.y + pad));
    ImGui::PushID(static_cast<int>(i));
    const bool clicked = ImGui::InvisibleButton("##seg", ImVec2(widths[i], itemH));
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiID segId = ImGui::GetItemID();
    ImGui::PopID();
    if (clicked && *current != static_cast<int>(i)) {
      *current = static_cast<int>(i);
      changed = true;
    }
    const bool active = *current == static_cast<int>(i);
    const float ht = tween(segId, hovered && !active ? 1.0f : 0.0f, 140, Ease::Ease);
    const ImVec2 min(x, start.y + pad), max(x + widths[i], start.y + pad + itemH);
    if (ht > 0) dl->AddRectFilled(min, max, withAlpha(t.fillHover, ht), pr);
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    TextStyle s = ts;
    s.color = active ? t.textPrimary : detail::lerpColor(t.textSecondary, t.textPrimary, ht);
    drawText(dl, ImVec2(x + 10.0f, std::round(start.y + pad + (itemH - lineBox(ts)) * 0.5f)), items[i], s);
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, 0);
  return changed;
}

bool tabs(const char* idStr, int* current, const std::vector<std::string>& items, float width) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems || items.empty()) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
  const TextStyle ts{13.0f, 500, 0, 1.5f};
  const float tabH = 28.0f;
  const ImVec2 start = window->DC.CursorPos;
  const ImRect bb(start, ImVec2(start.x + w, start.y + tabH + 8));
  ImDrawList* dl = window->DrawList;
  // Track: the card surface under the inset, so it reads on the theme background too.
  dl->AddRectFilled(bb.Min, bb.Max, t.glassTint, t.radiusMd + 2.0f);
  dl->AddRectFilled(bb.Min, bb.Max, t.inputBg, t.radiusMd + 2.0f);
  dl->AddRect(bb.Min, bb.Max, t.inputBorder, t.radiusMd + 2.0f, 1.0f);
  const float tabW = (w - 8) / static_cast<float>(items.size());
  // The pill slides between tabs (220ms).
  const float pos = tween(id, static_cast<float>(*current), 220, Ease::Spring);
  const ImVec2 imin(start.x + 4 + tabW * pos, start.y + 4), imax(imin.x + tabW, start.y + 4 + tabH);
  dl->AddRectFilled(imin, imax, t.controlBgHover, t.radiusMd);
  dl->AddRect(imin, imax, t.inputBorder, t.radiusMd, 1.0f);
  bool changed = false;
  ImGui::PushID(idStr);
  for (size_t i = 0; i < items.size(); ++i) {
    const ImVec2 p(start.x + 4 + tabW * static_cast<float>(i), start.y + 4);
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(static_cast<int>(i));
    if (ImGui::InvisibleButton("##tab", ImVec2(tabW, tabH)) && *current != static_cast<int>(i)) {
      *current = static_cast<int>(i);
      changed = true;
    }
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float ht = tween(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 140, Ease::Ease);
    ImGui::PopID();
    TextStyle s = ts;
    s.color = *current == static_cast<int>(i) ? t.textPrimary : detail::lerpColor(t.textSecondary, t.textPrimary, ht);
    const float tw = textSize(items[i], s.size, s.weight).x;
    drawText(dl, ImVec2(std::round(p.x + (tabW - tw) * 0.5f), std::round(p.y + (tabH - lineBox(ts)) * 0.5f)), items[i], s);
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, 0);
  return changed;
}

void tooltip(const char* txt) {
  if (txt == nullptr || !ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) return;
  // Native `title` tooltips appear after a short rest; frames only run on
  // events, so ask for one when the delay is up.
  constexpr float kDelay = 0.6f;
  const float hoveredFor = GImGui->HoveredIdTimer;
  if (hoveredFor < kDelay) {
    requestRedrawIn(static_cast<int>((kDelay - hoveredFor) * 1000.0f) + 16);
    return;
  }
  const Tokens& t = tokens();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 5));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(0, 0, 0, 0));
  if (ImGui::BeginTooltip()) {
    // Raised glass behind the content (the window's size is known from last frame).
    const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = 6.0f;
    if (ws.x > 1 && ws.y > 1) glassPanel(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), gs);
    text(txt, TextStyle{12.0f, 450, t.textPrimary, 1.4f, true, 280.0f});
    ImGui::EndTooltip();
  }
  ImGui::PopStyleColor(1);
  ImGui::PopStyleVar(3);
}

}  // namespace shiba::ui
