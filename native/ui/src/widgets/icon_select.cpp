#include "shiba/ui/flags.hpp"
#include "shiba/ui/widgets/icon_select.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// Inset trigger: controlH (30px), padding 0 10px, gap 8px, 13px text, 16px icons.
constexpr float kPadX = 10.0f, kGap = 8.0f, kIcon = 16.0f, kFont = 13.0f;

void drawGlyph(ImDrawList* dl, const IconOption& o, ImVec2 pos, float lineH, float* x) {
  if (drawFlag(dl, o.flag, ImVec2(pos.x, pos.y + (lineH - kFlagH) * 0.5f), ImGui::GetStyle().Alpha)) {
    *x += kFlagW + kGap;
  } else if (o.icon) {
    drawImage(dl, *o.icon, ImVec2(pos.x, pos.y + (lineH - kIcon) * 0.5f), ImVec2(pos.x + kIcon, pos.y + (lineH + kIcon) * 0.5f),
              ImageFit::Contain);
    *x += kIcon + kGap;
  } else if (!o.emoji.empty()) {
    // Colour emoji need FreeType PNG support (not built); drawn as text glyphs.
    const float w = drawText(dl, pos, o.emoji, TextStyle{16.0f, 400, 0, lineH / 16.0f});
    *x += w + kGap;
  }
}

}  // namespace

bool iconSelect(const char* idStr, std::string* value, const std::vector<IconOption>& options, bool disabled,
                const char* placeholder) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const ImGuiID id = window->GetID(idStr);
  const Tokens& t = tokens();
  const float lineH = kFont * 1.5f;
  const float w = std::max(40.0f, ImGui::GetContentRegionAvail().x);
  const float h = t.controlH;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  if (disabled) ImGui::BeginDisabled();
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (disabled) ImGui::EndDisabled();
  const std::string popupId = std::string("##iconselect-menu") + idStr;
  if (pressed && !disabled) ImGui::OpenPopup(popupId.c_str());
  const bool open = ImGui::IsPopupOpen(popupId.c_str());
  if (hovered && !disabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const float alpha = (disabled ? 0.5f : 1.0f) * ImGui::GetStyle().Alpha;
  ImDrawList* dl = window->DrawList;
  const float hoverT = tween(id, (hovered || open) && !disabled ? 1.0f : 0.0f, 140, Ease::Ease);
  const float ringT = tween(detail::subId(id, "ring"), open ? 1.0f : 0.0f, 140, Ease::Ease);
  const float r = t.radiusMd;
  dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.inputBg, alpha), r);
  if (hoverT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillSubtle, alpha * hoverT * 0.6f), r);
  dl->AddRect(bb.Min, bb.Max, withAlpha(detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT), alpha), r, 1.0f);
  if (ringT > 0)
    dl->AddRect(ImVec2(bb.Min.x - 1.0f, bb.Min.y - 1.0f), ImVec2(bb.Max.x + 1.0f, bb.Max.y + 1.0f), withAlpha(t.focusRing, ringT * alpha),
                r + 1.0f, 2.0f);
  const IconOption* selected = nullptr;
  for (const auto& o : options)
    if (o.value == *value) selected = &o;
  float x = bb.Min.x + 1 + kPadX;
  const float y = std::round(bb.Min.y + (h - lineH) * 0.5f);
  if (selected) drawGlyph(dl, *selected, ImVec2(x, y), lineH, &x);
  const std::string label = selected ? selected->label : (placeholder ? placeholder : "Select…");
  const float chevronX = bb.Max.x - 1 - kPadX - 12.0f;
  drawText(dl, ImVec2(x, y), ellipsize(label, chevronX - kGap - x, kFont, 400),
           TextStyle{kFont, 400, withAlpha(selected ? t.textPrimary : t.textTertiary, alpha), 1.5f});
  drawIcon(dl, IconId::ChevronDown, ImVec2(chevronX, std::round(y + (lineH - 12.0f) * 0.5f)), 12.0f,
           withAlpha(detail::lerpColor(t.textTertiary, t.textSecondary, hoverT), alpha));

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = w;
  ps.padding = ImVec2(4, 4);
  ps.rounding = 8.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    const float itemH = 28.0f;
    const float innerW = w - 2 - 8;
    ImGui::SetNextWindowSizeConstraints(ImVec2(innerW, 0), ImVec2(innerW, 280.0f - 10.0f));  // max-height 280px
    ImGui::BeginChild("##options", ImVec2(innerW, 0), ImGuiChildFlags_AutoResizeY);
    ImDrawList* mdl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < options.size(); ++i) {
      const IconOption& o = options[i];
      ImGui::PushID(static_cast<int>(i));
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const bool active = o.value == *value;
      if (ImGui::InvisibleButton("##opt", ImVec2(innerW, itemH))) {
        *value = o.value;
        changed = true;
        ImGui::CloseCurrentPopup();
      }
      const bool oh = ImGui::IsItemHovered();
      if (oh) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const float oht = tween(ImGui::GetItemID(), oh ? 1.0f : 0.0f, 100, Ease::Ease);
      if (active) mdl->AddRectFilled(p, ImVec2(p.x + innerW, p.y + itemH), detail::styleAlpha(t.fillActive), t.radiusSm);
      if (oht > 0 && !active) mdl->AddRectFilled(p, ImVec2(p.x + innerW, p.y + itemH), detail::styleAlpha(withAlpha(t.fillHover, oht * 1.4f)), t.radiusSm);
      float ox = p.x + 8.0f;
      const float oy = std::round(p.y + (itemH - lineH) * 0.5f);
      drawGlyph(mdl, o, ImVec2(ox, oy), lineH, &ox);
      const float checkW = active ? 22.0f : 0.0f;
      drawText(mdl, ImVec2(ox, oy), ellipsize(o.label, p.x + innerW - 8.0f - checkW - ox, kFont, active ? 500 : 400),
               TextStyle{kFont, active ? 500 : 400, detail::styleAlpha(active ? t.textPrimary : mix(t.textPrimary, t.textSecondary, 0.5f)), 1.5f});
      if (active)
        drawIcon(mdl, IconId::Check, ImVec2(p.x + innerW - 8.0f - 14.0f, std::round(p.y + (itemH - 14.0f) * 0.5f)), 14.0f,
                 detail::styleAlpha(t.accentText));
      ImGui::PopID();
    }
    ImGui::EndChild();
    detail::endPanelPopup();
  }
  return changed;
}

}  // namespace shiba::ui
