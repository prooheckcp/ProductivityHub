#include "shiba/ui/widgets/icon_select.hpp"

#include <imgui_internal.h>

#include <algorithm>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// IconSelect.css: trigger padding 9px 12px, gap 8px, 14px text, 20px icons.
constexpr float kPadX = 12.0f, kPadY = 9.0f, kGap = 8.0f, kIcon = 20.0f;

void drawGlyph(ImDrawList* dl, const IconOption& o, ImVec2 pos, float lineH, float* x) {
  if (o.icon) {
    drawImage(dl, *o.icon, ImVec2(pos.x, pos.y + (lineH - kIcon) * 0.5f), ImVec2(pos.x + kIcon, pos.y + (lineH + kIcon) * 0.5f),
              ImageFit::Contain);
    *x += kIcon + kGap;
  } else if (!o.emoji.empty()) {
    // Colour emoji need FreeType PNG support (not built); drawn as text glyphs.
    const float w = drawText(dl, pos, o.emoji, TextStyle{17.0f, 400, 0, lineH / 17.0f});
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
  const float lineH = 14.0f * 1.5f;
  const float w = std::max(40.0f, ImGui::GetContentRegionAvail().x);
  const float h = lineH + 2 * kPadY + 2;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  if (disabled) ImGui::BeginDisabled();
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (disabled) ImGui::EndDisabled();
  const std::string popupId = std::string("##iconselect-menu") + idStr;
  if (pressed && !disabled) ImGui::OpenPopup(popupId.c_str());
  const float alpha = disabled ? 0.55f : 1.0f;
  ImDrawList* dl = window->DrawList;
  const float hoverT = tween(id, hovered && !disabled ? 1.0f : 0.0f, 150, Ease::Ease);
  dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.surfaceSunken, alpha), 10.0f);
  dl->AddRect(bb.Min, bb.Max, withAlpha(detail::lerpColor(t.border, t.accent, hoverT), alpha), 10.0f, 1.0f);
  const IconOption* selected = nullptr;
  for (const auto& o : options)
    if (o.value == *value) selected = &o;
  float x = bb.Min.x + 1 + kPadX;
  const float y = bb.Min.y + 1 + kPadY;
  if (selected) drawGlyph(dl, *selected, ImVec2(x, y), lineH, &x);
  const std::string label = selected ? selected->label : (placeholder ? placeholder : "Select…");
  const float chevronX = bb.Max.x - 1 - kPadX - 14.0f;
  drawText(dl, ImVec2(x, y), ellipsize(label, chevronX - kGap - x, 14.0f, 400),
           TextStyle{14.0f, 400, withAlpha(t.textPrimary, alpha), 1.5f});
  drawIcon(dl, IconId::ChevronDown, ImVec2(chevronX, y + (lineH - 14.0f) * 0.5f), 14.0f, withAlpha(t.textTertiary, alpha));

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = w;
  ps.padding = ImVec2(4, 4);
  ps.rounding = 10.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    const float itemH = lineH + 16.0f;  // padding 8px 10px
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
      if (active || oh)
        mdl->AddRectFilled(p, ImVec2(p.x + innerW, p.y + itemH), active ? t.surfaceActive : t.surfaceHover, 7.0f);
      float ox = p.x + 10.0f;
      drawGlyph(mdl, o, ImVec2(ox, p.y + 8.0f), lineH, &ox);
      drawText(mdl, ImVec2(ox, p.y + 8.0f), ellipsize(o.label, p.x + innerW - 10.0f - ox, 14.0f, active ? 600 : 400),
               TextStyle{14.0f, active ? 600 : 400, t.textPrimary, 1.5f});
      ImGui::PopID();
    }
    ImGui::EndChild();
    detail::endPanelPopup();
  }
  return changed;
}

}  // namespace shiba::ui
