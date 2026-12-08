#include "shiba/ui/widgets/form.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/icon_select.hpp"
#include "util.hpp"

namespace shiba::ui {

void formLabel(const std::string& label) {
  text(label, TextStyle{12.5f, 550, tokens().textSecondary, 1.5f});
  gap(6);
}

bool textInput(const char* idStr, std::string* value, const TextInputOptions& o) {
  const Tokens& t = tokens();
  const ImGuiID id = ImGui::GetID(idStr);
  const bool focused = ImGui::GetActiveID() == id;
  pushFont(o.fontSize, o.fontWeight);
  // CSS line box (line-height 1.5) inside padding 8px 10px.
  const float glyph = glyphBoxHeight(o.fontSize, o.fontWeight);
  const float padY = 8.0f + (o.fontSize * 1.5f - glyph) * 0.5f;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, t.radiusSm);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_Border, focused ? t.accent : t.border);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, t.surface);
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
  if (ImGui::IsItemActive() != focused) requestRedraw();  // border colour follows focus
  if (ImGui::IsItemActive()) {
    // outline: 2px solid accent 40%, outline-offset 1px
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddRect(ImVec2(min.x - 2, min.y - 2), ImVec2(max.x + 2, max.y + 2), setAlpha(t.accent, 0.4f),
                                        t.radiusSm + 2, 2.0f);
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
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + 40, window->DC.CursorPos.y + 24));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (pressed) *on = !*on;
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  ImDrawList* dl = window->DrawList;
  const float onT = tween(id, *on ? 1.0f : 0.0f, 140, Ease::Ease);
  const float knobT = tween(id + 1, *on ? 1.0f : 0.0f, 160, Ease::Spring);
  dl->AddRectFilled(bb.Min, bb.Max, t.surfaceSunken, 12.0f);
  dl->AddRect(bb.Min, bb.Max, withAlpha(t.border, 1.0f - onT), 12.0f, 1.0f);
  if (onT > 0) fillRoundedGradient(dl, bb.Min, bb.Max, 12.0f, 135.0f, withAlpha(t.accent, onT), withAlpha(t.accent2, onT));
  const ImVec2 kmin(bb.Min.x + 1 + 2 + 16.0f * knobT, bb.Min.y + 1 + 2);
  const ImVec2 kmax(kmin.x + 18, kmin.y + 18);
  drawShadow(dl, kmin, kmax, 9.0f, t.shadowSm);
  dl->AddRectFilled(kmin, kmax, detail::lerpColor(t.surface, IM_COL32_WHITE, onT), 9.0f);
  return pressed;
}

bool segmented(const char* idStr, int* current, const std::vector<std::string>& items) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const TextStyle ts{12.5f, 600, 0, 1.5f};
  const float itemH = 5 * 2 + lineBox(ts);
  float total = 2 + 2 * 2;  // border + padding
  std::vector<float> widths;
  for (const auto& s : items) {
    widths.push_back(textSize(s, ts.size, ts.weight).x + 24.0f);  // padding 5px 12px
    total += widths.back();
  }
  total += 2.0f * static_cast<float>(std::max<size_t>(1, items.size()) - 1);  // gap 2px
  const ImVec2 start = window->DC.CursorPos;
  const ImRect bb(start, ImVec2(start.x + total, start.y + itemH + 6));
  ImGui::PushID(idStr);
  ImDrawList* dl = window->DrawList;
  dl->AddRectFilled(bb.Min, bb.Max, t.surface, t.radiusSm);
  dl->AddRect(bb.Min, bb.Max, t.border, t.radiusSm, 1.0f);
  bool changed = false;
  float x = start.x + 3;
  for (size_t i = 0; i < items.size(); ++i) {
    ImGui::SetCursorScreenPos(ImVec2(x, start.y + 3));
    ImGui::PushID(static_cast<int>(i));
    const bool clicked = ImGui::InvisibleButton("##seg", ImVec2(widths[i], itemH));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    if (clicked && *current != static_cast<int>(i)) {
      *current = static_cast<int>(i);
      changed = true;
    }
    const ImVec2 min(x, start.y + 3), max(x + widths[i], start.y + 3 + itemH);
    const bool active = *current == static_cast<int>(i);
    ImU32 col = t.textSecondary;
    if (active) {
      fillAccentGradient(dl, min, max, 6.0f);
      col = t.accentContrast;
    } else if (hovered) {
      dl->AddRectFilled(min, max, t.surfaceHover, 6.0f);
      col = t.textPrimary;
    }
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    TextStyle s = ts;
    s.color = col;
    drawText(dl, ImVec2(x + 12.0f, start.y + 3 + 5), items[i], s);
    x += widths[i] + 2;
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
  const TextStyle ts{14.0f, 600, 0, 1.5f};
  const float tabH = 16.0f + lineBox(ts);  // padding 8px 10px
  const ImVec2 start = window->DC.CursorPos;
  const ImRect bb(start, ImVec2(start.x + w, start.y + tabH + 8));
  ImDrawList* dl = window->DrawList;
  dl->AddRectFilled(bb.Min, bb.Max, t.surfaceSunken, 11.0f);
  const float tabW = (w - 8) / static_cast<float>(items.size());
  // transition: transform 260ms cubic-bezier(.4, 0, .2, 1)
  const float pos = tween(id, static_cast<float>(*current), 260, Ease::EaseInOut);
  const ImVec2 imin(start.x + 4 + tabW * pos, start.y + 4), imax(imin.x + tabW, start.y + 4 + tabH);
  drawShadow(dl, imin, imax, 8.0f, Shadow{1.0f, 3.0f, rgba(0, 0, 0, 0.1f)});
  dl->AddRectFilled(imin, imax, IM_COL32_WHITE, 8.0f);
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
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    TextStyle s = ts;
    s.color = *current == static_cast<int>(i) ? t.textPrimary : t.textSecondary;
    const float tw = textSize(items[i], s.size, s.weight).x;
    drawText(dl, ImVec2(p.x + (tabW - tw) * 0.5f, p.y + 8.0f), items[i], s);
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
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, t.surface);
  ImGui::PushStyleColor(ImGuiCol_Border, t.border);
  if (ImGui::BeginTooltip()) {
    text(txt, TextStyle{12.0f, 400, t.textPrimary, 1.4f, true, 280.0f});
    ImGui::EndTooltip();
  }
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);
}

}  // namespace shiba::ui
