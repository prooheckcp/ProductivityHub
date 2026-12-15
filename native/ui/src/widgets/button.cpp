#include "shiba/ui/widgets/button.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// 30px controls: 13/500 label, padding 0 12px, radius 6 (DESIGN.md "Buttons").
constexpr float kPadX = 12.0f, kHeight = 30.0f, kFont = 13.0f, kWeight = 500, kLine = 1.4f, kGap = 6.0f, kRadius = 6.0f;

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
  m.size = ImVec2(o.width > 0 ? o.width : m.contentW + 2 * kPadX + 2, std::max(kHeight, m.lineH + 10.0f));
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
  const detail::Interaction in = detail::interaction(id, hovered, held);
  const float alpha = (o.disabled ? 0.45f : 1.0f) * ImGui::GetStyle().Alpha;
  const ImVec2 min = bb.Min, max = bb.Max;
  ImDrawList* dl = window->DrawList;

  ImU32 textCol = t.textPrimary;
  switch (o.variant) {
    case ButtonVariant::Primary: {
      // Flat accent, hover lightens, press darkens.
      dl->AddRectFilled(min, max, withAlpha(t.accent, alpha), kRadius);
      if (in.hover > 0) dl->AddRectFilled(min, max, setAlpha(IM_COL32_WHITE, 0.08f * in.hover * alpha), kRadius);
      if (in.press > 0) dl->AddRectFilled(min, max, setAlpha(IM_COL32_BLACK, 0.12f * in.press * alpha), kRadius);
      textCol = withAlpha(t.accentContrast, alpha);
      break;
    }
    case ButtonVariant::Danger: {
      // Red text on a faint red tint with a red hairline; hover deepens the tint.
      dl->AddRectFilled(min, max, withAlpha(t.dangerSoft, (0.7f + 0.6f * in.hover) * alpha), kRadius);
      if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, in.press * alpha), kRadius);
      dl->AddRect(min, max, setAlpha(t.danger, (0.28f + 0.14f * in.hover) * alpha), kRadius, 1.0f);
      textCol = withAlpha(mix(t.ink, t.danger, t.dark ? 0.12f : 0.06f), alpha);
      break;
    }
    case ButtonVariant::Secondary: {
      // Solid surface + hairline border.
      dl->AddRectFilled(min, max, withAlpha(detail::lerpColor(t.controlBg, t.controlBgHover, in.hover), alpha), kRadius);
      if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, in.press * alpha), kRadius);
      dl->AddRect(min, max, withAlpha(detail::lerpColor(t.inputBorder, t.inputBorderHover, in.hover), alpha), kRadius, 1.0f);
      textCol = withAlpha(t.textPrimary, alpha);
      break;
    }
    case ButtonVariant::Ghost:
      if (in.hover > 0) dl->AddRectFilled(min, max, withAlpha(t.fillHover, alpha * in.hover), kRadius);
      if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, alpha * in.press), kRadius);
      textCol = withAlpha(detail::lerpColor(t.textSecondary, t.textPrimary, in.hover), alpha);
      break;
    case ButtonVariant::DangerGhost:
      if (in.hover > 0) dl->AddRectFilled(min, max, withAlpha(t.dangerSoft, alpha * in.hover), kRadius);
      if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, alpha * in.press), kRadius);
      textCol = withAlpha(t.danger, alpha);
      break;
  }
  // inline-flex, align-items: center; content starts at the left padding (or is
  // centred when the button is wider than its content).
  float x = std::round(min.x + 1 + std::max(kPadX, (m.size.x - 2 - m.contentW) * 0.5f));
  const float midY = (min.y + max.y) * 0.5f;
  if (o.icon) {
    drawIcon(dl, *o.icon, ImVec2(x, std::round(midY - o.iconSize * 0.5f)), o.iconSize, textCol);
    x += o.iconSize + kGap;
  }
  if (!text.empty()) {
    TextStyle ts{kFont, static_cast<int>(kWeight), textCol, kLine};
    drawText(dl, ImVec2(x, std::round(midY - kFont * kLine * 0.5f)), text, ts);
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
  const detail::Interaction in = detail::interaction(id, hovered, held);
  const float hoverT = in.hover;
  ImDrawList* dl = window->DrawList;
  if (o.bordered) {
    // Floating pill: a small solid surface with a hairline border.
    GlassStyle gs;
    gs.level = GlassLevel::Card;
    gs.rounding = o.rounding;
    glassPanel(dl, bb.Min, bb.Max, gs);
    if (hoverT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(o.hoverBg ? o.hoverBg : t.fillHover, hoverT), o.rounding);
  } else if (hoverT > 0) {
    dl->AddRectFilled(bb.Min, bb.Max, withAlpha(o.hoverBg ? o.hoverBg : t.fillHover, hoverT), o.rounding);
  }
  if (in.press > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, in.press), o.rounding);
  const ImU32 col = o.color ? o.color : detail::lerpColor(t.textSecondary, t.textPrimary, hoverT);
  drawIcon(dl, icon, ImVec2(bb.Min.x + (bw - o.iconSize) * 0.5f, bb.Min.y + (o.size - o.iconSize) * 0.5f), o.iconSize, col);
  if (o.tooltip && hovered) tooltip(o.tooltip);
  return pressed;
}

void drawRoundButton(ImDrawList* dl, ImVec2 min, ImVec2 max, ImGuiID id, bool hovered, bool held, RoundButtonVariant variant,
                     float alpha) {
  const Tokens& t = tokens();
  const float r = (max.x - min.x) * 0.5f;
  const float hoverT = tween(ImHashStr("hover", 0, id), hovered ? 1.0f : 0.0f, 140, Ease::Ease);
  const float pressT = tween(ImHashStr("press", 0, id), held ? 1.0f : 0.0f, 90, Ease::EaseOut);
  if (variant == RoundButtonVariant::Primary) {
    // Flat accent disc.
    dl->AddRectFilled(min, max, withAlpha(t.accent, alpha), r);
    if (hoverT > 0) dl->AddRectFilled(min, max, setAlpha(IM_COL32_WHITE, 0.08f * hoverT * alpha), r);
    if (pressT > 0) dl->AddRectFilled(min, max, setAlpha(IM_COL32_BLACK, 0.12f * pressT * alpha), r);
  } else {
    // Solid surface + hairline.
    dl->AddRectFilled(min, max, withAlpha(mix(t.controlBgHover, t.controlBg, hoverT), alpha), r);
    if (pressT > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, pressT * alpha), r);
    dl->AddRect(min, max, withAlpha(mix(t.inputBorderHover, t.inputBorder, hoverT), alpha), r, 1.0f);
  }
}

bool roundIconButton(const char* idStr, IconId icon, const RoundIconButtonOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + o.size, window->DC.CursorPos.y + o.size));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false, pressed = false;
  if (o.disabled) {
    ImGui::BeginDisabled();
    ImGui::ButtonBehavior(bb, id, &hovered, &held);
    ImGui::EndDisabled();
    hovered = held = false;
  } else {
    pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  }
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  const float alpha = (o.disabled ? 0.45f : 1.0f) * ImGui::GetStyle().Alpha;
  drawRoundButton(window->DrawList, bb.Min, bb.Max, id, hovered, held, o.variant, alpha);
  const ImU32 iconCol = o.iconColor ? o.iconColor : (o.variant == RoundButtonVariant::Primary ? t.accentContrast : t.textPrimary);
  drawIcon(window->DrawList, icon, ImVec2(std::round(bb.Min.x + (o.size - o.iconSize) * 0.5f), std::round(bb.Min.y + (o.size - o.iconSize) * 0.5f)),
           o.iconSize, withAlpha(iconCol, alpha));
  if (o.tooltip && hovered) tooltip(o.tooltip);
  return pressed && !o.disabled;
}

}  // namespace shiba::ui
