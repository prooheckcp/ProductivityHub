#include "styled_controls.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>

#include "../widgets/util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::accounts {

size_t utf8Length(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s)
    if ((c & 0xC0) != 0x80) ++n;
  return n;
}

void utf8Truncate(std::string* s, size_t n) {
  size_t count = 0;
  for (size_t i = 0; i < s->size(); ++i) {
    if ((static_cast<unsigned char>((*s)[i]) & 0xC0) != 0x80) {
      if (count == n) {
        s->resize(i);
        return;
      }
      ++count;
    }
  }
}

std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

float styledInputHeight(const InputStyle& st) { return st.fontSize * st.lineHeight + 2 * st.padding.y + 2.0f; }

bool styledInput(const char* idStr, std::string* value, const InputStyle& st, bool* submitted) {
  const Tokens& t = tokens();
  const ImGuiID id = ImGui::GetID(idStr);
  const bool focused = ImGui::GetActiveID() == id;
  pushFont(st.fontSize, st.fontWeight);
  // CSS box: border 1 + padding + a line box; ImGui centres the glyph box in the frame.
  const float glyph = glyphBoxHeight(st.fontSize, st.fontWeight);
  const float height = styledInputHeight(st);
  const float padY = (height - glyph) * 0.5f;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(st.padding.x + 1.0f, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, st.radius);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  const ImU32 border = st.border ? st.border : t.border;
  const ImU32 focusBorder = st.focusBorder ? st.focusBorder : t.accent;
  ImGui::PushStyleColor(ImGuiCol_Border, focused ? focusBorder : border);
  const ImU32 bg = st.background ? st.background : t.surface;
  ImGui::PushStyleColor(ImGuiCol_FrameBg, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, bg);
  ImGui::PushStyleColor(ImGuiCol_Text, st.textColor ? st.textColor : t.textPrimary);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, rgba(169, 169, 169));  // ::placeholder darkgray
  const float w = st.width > 0 ? st.width : ImGui::GetContentRegionAvail().x;
  ImGuiInputTextFlags flags = st.password ? ImGuiInputTextFlags_Password : 0;
  if (st.autoFocus && !ImGui::IsAnyItemActive() && ImGui::GetFrameCount() > 1) {
    static ImGuiID focusedOnce = 0;
    if (focusedOnce != id) {
      ImGui::SetKeyboardFocusHere();
      focusedOnce = id;
    }
  }
  ImGui::SetNextItemWidth(w);
  // Right padding for an overlaid button: shrink the text area via a clip.
  bool changed = st.placeholder ? ImGui::InputTextWithHint(idStr, st.placeholder, value, flags)
                                : ImGui::InputText(idStr, value, flags);
  const bool active = ImGui::IsItemActive();
  if (submitted) *submitted = (active || ImGui::IsItemDeactivated()) && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
  ImGui::PopStyleColor(6);
  ImGui::PopStyleVar(3);
  popFont();
  if (changed && st.maxLength > 0 && utf8Length(*value) > static_cast<size_t>(st.maxLength))
    utf8Truncate(value, static_cast<size_t>(st.maxLength));
  if (active != focused) requestRedraw();
  if (active && st.focusRing) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRect(ImVec2(min.x - 3, min.y - 3), ImVec2(max.x + 3, max.y + 3), st.focusRing, st.radius + 3, 3.0f);  // stroked inside (ImGui 1.92.8)
  }
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return changed;
}

BoxState boxButton(const char* idStr, ImVec2 size, bool disabled) {
  BoxState s;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return s;
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return s;
  if (disabled) {
    ImGui::BeginDisabled();
    ImGui::ButtonBehavior(bb, id, &s.hovered, &s.held);
    ImGui::EndDisabled();
    s.hovered = s.held = false;
    return s;
  }
  s.clicked = ImGui::ButtonBehavior(bb, id, &s.hovered, &s.held);
  if (s.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  return s;
}

bool nativeSelect(const char* idStr, std::string* value, const std::vector<SelectOption>& options, const SelectStyle& st) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float lineH = st.fontSize * 1.2f;
  const float w = st.width > 0 ? std::min(st.width, std::max(40.0f, ImGui::GetContentRegionAvail().x))
                               : std::max(40.0f, ImGui::GetContentRegionAvail().x);
  const float h = lineH + 2 * st.padding.y + 2;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const std::string popupId = std::string("##native-select") + idStr;
  if (pressed) ImGui::OpenPopup(popupId.c_str());
  const bool open = ImGui::IsPopupOpen(popupId.c_str());
  ImDrawList* dl = window->DrawList;
  const ImU32 bg = st.background ? st.background : t.surface;
  const float hoverT = tween(id, hovered ? 1.0f : 0.0f, 150, Ease::Ease);
  dl->AddRectFilled(bb.Min, bb.Max, st.hoverBackground ? detail::lerpColor(bg, st.hoverBackground, hoverT) : bg, st.radius);
  dl->AddRect(bb.Min, bb.Max, open ? t.accent : (st.border ? st.border : t.border), st.radius, 1.0f);
  const SelectOption* selected = nullptr;
  for (const auto& o : options)
    if (o.value == *value) selected = &o;
  const float x = bb.Min.x + 1 + st.padding.x;
  const float y = bb.Min.y + 1 + st.padding.y;
  const float chevronX = bb.Max.x - 1 - 8.0f - 12.0f;
  drawText(dl, ImVec2(x, y), ellipsize(selected ? selected->label : "", chevronX - 6 - x, st.fontSize, 400),
           TextStyle{st.fontSize, 400, t.textPrimary, 1.2f});
  drawIcon(dl, IconId::ChevronDown, ImVec2(chevronX, y + (lineH - 12.0f) * 0.5f), 12.0f, t.textSecondary);

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = std::max(w, 200.0f);
  ps.padding = ImVec2(4, 4);
  ps.rounding = 8.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    const float itemH = st.fontSize * 1.5f + 10.0f;
    const float innerW = ps.width - 2 - 8;
    ImGui::SetNextWindowSizeConstraints(ImVec2(innerW, 0), ImVec2(innerW, 320.0f));
    ImGui::BeginChild("##opts", ImVec2(innerW, 0), ImGuiChildFlags_AutoResizeY);
    ImDrawList* mdl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < options.size(); ++i) {
      const SelectOption& o = options[i];
      ImGui::PushID(static_cast<int>(i));
      const ImVec2 p = ImGui::GetCursorScreenPos();
      if (ImGui::InvisibleButton("##o", ImVec2(innerW, itemH))) {
        if (*value != o.value) changed = true;
        *value = o.value;
        ImGui::CloseCurrentPopup();
      }
      const bool hov = ImGui::IsItemHovered();
      const bool sel = o.value == *value;
      if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (hov || sel)
        mdl->AddRectFilled(p, ImVec2(p.x + innerW, p.y + itemH), sel ? mix(t.accent, t.surface, 0.12f) : t.surfaceHover, 6.0f);
      drawText(mdl, ImVec2(p.x + 10, p.y + 5), ellipsize(o.label, innerW - 20, st.fontSize, sel ? 600 : 400),
               TextStyle{st.fontSize, sel ? 600 : 400, t.textPrimary, 1.5f});
      if (sel && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(0.5f);
      ImGui::PopID();
    }
    ImGui::EndChild();
    detail::endPanelPopup();
  }
  if (changed) requestRedraw();
  return changed;
}

void fillGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float angleDeg, ImU32 from, ImU32 to) {
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRectFilled(min, max, IM_COL32_WHITE, rounding);
  // CSS gradient line: through the centre at angleDeg (0 = to top, clockwise),
  // long enough that the corners land on 0% and 100%.
  const float a = angleDeg * 3.14159265f / 180.0f;
  const ImVec2 dir(std::sin(a), -std::cos(a));
  const float w = max.x - min.x, h = max.y - min.y;
  const float len = std::fabs(w * dir.x) + std::fabs(h * dir.y);
  const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
  auto ch = [](ImU32 col, int shift) { return static_cast<float>((col >> shift) & 0xFF); };
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    float t = len > 0 ? ((v.pos.x - c.x) * dir.x + (v.pos.y - c.y) * dir.y) / len + 0.5f : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float shapeA = ch(v.col, IM_COL32_A_SHIFT) / 255.0f;  // 0 on the anti-aliased fringe
    auto lerp = [&](int shift) { return ch(from, shift) + (ch(to, shift) - ch(from, shift)) * t; };
    v.col = IM_COL32(static_cast<int>(lerp(IM_COL32_R_SHIFT) + 0.5f), static_cast<int>(lerp(IM_COL32_G_SHIFT) + 0.5f),
                     static_cast<int>(lerp(IM_COL32_B_SHIFT) + 0.5f),
                     static_cast<int>(lerp(IM_COL32_A_SHIFT) * shapeA + 0.5f));
  }
}

}  // namespace shiba::ui::accounts
