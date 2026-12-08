#include "shiba/ui/widgets/button.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// .btn: padding 7px 14px; font-size 13px; font-weight 550; line-height 1.4; border 1px.
constexpr float kPadX = 14.0f, kPadY = 7.0f, kFont = 13.0f, kWeight = 550, kLine = 1.4f, kGap = 6.0f, kRadius = 10.0f;

struct Metrics {
  float textW;
  float contentW;
  float lineH;
  ImVec2 size;
};

Metrics measure(std::string_view text, const ButtonOptions& o) {
  Metrics m{};
  m.textW = text.empty() ? 0.0f : textSize(text, kFont, kWeight).x;
  m.contentW = m.textW + (o.icon ? o.iconSize + (text.empty() ? 0.0f : kGap) : 0.0f);
  m.lineH = std::max(kFont * kLine, o.icon ? o.iconSize : 0.0f);
  m.size = ImVec2(o.width > 0 ? o.width : m.contentW + 2 * kPadX + 2, m.lineH + 2 * kPadY + 2);
  return m;
}

}  // namespace

ImVec2 buttonSize(std::string_view label, const ButtonOptions& options) {
  return measure(detail::visibleLabel(label), options).size;
}

bool button(std::string_view label, const ButtonOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const std::string_view text = detail::visibleLabel(label);
  const ImGuiID id = window->GetID(label.data(), label.data() + label.size());
  const Metrics m = measure(text, o);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + m.size.x, window->DC.CursorPos.y + m.size.y));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;

  bool hovered = false, held = false;
  bool pressed = false;
  if (o.disabled) {
    ImGui::BeginDisabled();
    ImGui::ButtonBehavior(bb, id, &hovered, &held);
    ImGui::EndDisabled();
    hovered = held = false;
  } else {
    pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  }
  if (hovered && !o.disabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  const Tokens& t = tokens();
  // :hover lifts 2px with shadow-md; :active drops back.
  const float lift = tween(id, hovered && !held ? -2.0f : 0.0f, 160, Ease::Spring);
  const float hoverT = tween(id + 1, hovered ? 1.0f : 0.0f, 120, Ease::Ease);
  const float shadowT = tween(id + 2, hovered ? 1.0f : 0.0f, 160, Ease::Ease);
  const float alpha = (o.disabled ? 0.5f : 1.0f) * ImGui::GetStyle().Alpha;
  const ImVec2 min(bb.Min.x, bb.Min.y + lift), max(bb.Max.x, bb.Max.y + lift);
  ImDrawList* dl = window->DrawList;

  if (shadowT > 0.0f) {
    Shadow sh = t.shadowMd;
    sh.color = withAlpha(sh.color, shadowT * alpha);
    drawShadow(dl, min, max, kRadius, sh);
  }
  ImU32 textCol = t.textPrimary;
  switch (o.variant) {
    case ButtonVariant::Primary: {
      const float a = alpha * (1.0f - 0.12f * hoverT);  // opacity .88 on hover
      fillRoundedGradient(dl, min, max, kRadius, 135.0f, withAlpha(t.accent, a), withAlpha(t.accent2, a));
      textCol = withAlpha(t.accentContrast, a);
      break;
    }
    case ButtonVariant::Secondary:
      dl->AddRectFilled(min, max, withAlpha(detail::lerpColor(t.surface, t.surfaceHover, hoverT), alpha), kRadius);
      dl->AddRect(min, max, withAlpha(t.border, alpha), kRadius, 1.0f);
      textCol = withAlpha(t.textPrimary, alpha);
      break;
    case ButtonVariant::Ghost:
      if (hoverT > 0) dl->AddRectFilled(min, max, withAlpha(t.surfaceHover, alpha * hoverT), kRadius);
      textCol = withAlpha(detail::lerpColor(t.textSecondary, t.textPrimary, hoverT), alpha);
      break;
    case ButtonVariant::Danger: {
      const float a = alpha * (1.0f - 0.1f * hoverT);  // opacity .9 on hover
      dl->AddRectFilled(min, max, withAlpha(t.danger, a), kRadius);
      textCol = withAlpha(IM_COL32_WHITE, a);
      break;
    }
  }
  // inline-flex, align-items: center; content starts at the left padding (or is
  // centred when the button is wider than its content).
  float x = min.x + 1 + std::max(kPadX, (m.size.x - 2 - m.contentW) * 0.5f);
  const float lineTop = min.y + 1 + kPadY;
  if (o.icon) {
    drawIcon(dl, *o.icon, ImVec2(x, lineTop + (m.lineH - o.iconSize) * 0.5f), o.iconSize, textCol);
    x += o.iconSize + kGap;
  }
  if (!text.empty()) {
    TextStyle ts{kFont, static_cast<int>(kWeight), textCol, kLine};
    drawText(dl, ImVec2(x, lineTop + (m.lineH - kFont * kLine) * 0.5f), text, ts);
  }
  if (o.tooltip && hovered) tooltip(o.tooltip);
  return pressed && !o.disabled;
}

bool iconButton(const char* idStr, IconId icon, const IconButtonOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const ImGuiID id = window->GetID(idStr);
  const float bw = o.width > 0 ? o.width : o.size;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + bw, window->DC.CursorPos.y + o.size));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  const float hoverT = tween(id, hovered ? 1.0f : 0.0f, 120, Ease::Ease);
  ImDrawList* dl = window->DrawList;
  if (o.bordered) {
    drawShadow(dl, bb.Min, bb.Max, o.rounding, t.shadowSm);
    dl->AddRectFilled(bb.Min, bb.Max, detail::lerpColor(t.surface, o.hoverBg ? o.hoverBg : t.surfaceHover, hoverT), o.rounding);
    dl->AddRect(bb.Min, bb.Max, t.border, o.rounding, 1.0f);
  } else if (hoverT > 0) {
    dl->AddRectFilled(bb.Min, bb.Max, withAlpha(o.hoverBg ? o.hoverBg : t.surfaceHover, hoverT), o.rounding);
  }
  const ImU32 col = o.color ? o.color : detail::lerpColor(t.textSecondary, t.textPrimary, hoverT);
  drawIcon(dl, icon, ImVec2(bb.Min.x + (bw - o.iconSize) * 0.5f, bb.Min.y + (o.size - o.iconSize) * 0.5f), o.iconSize, col);
  if (o.tooltip && hovered) tooltip(o.tooltip);
  return pressed;
}

}  // namespace shiba::ui
