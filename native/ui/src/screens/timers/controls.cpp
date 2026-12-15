#include "screens/timers/controls.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"

namespace shiba::ui::timers {

Press pressable(const char* id, const ImRect& bb, bool disabled, bool allowOverlap) {
  Press p;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return p;
  const ImGuiID gid = window->GetID(id);
  if (allowOverlap) ImGui::SetNextItemAllowOverlap();
  if (!ImGui::ItemAdd(bb, gid)) return p;
  if (disabled) return p;
  p.pressed = ImGui::ButtonBehavior(bb, gid, &p.hovered, &p.held);
  if (p.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  return p;
}

float tabularWidth(std::string_view s, const TextStyle& style) {
  TextStyle ts = style;
  ts.tabular = true;
  return textSize(s, ts).x;
}

float tabularWidth(std::string_view s, float size, int weight) {
  TextStyle ts;
  ts.size = size;
  ts.weight = weight;
  return tabularWidth(s, ts);
}

float drawTabular(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style) {
  TextStyle ts = style;
  ts.tabular = true;
  return drawText(dl, topLeft, s, ts);
}

float baselineOffset(float size, int weight, float lineHeight) {
  ImFont* f = font(weight);
  const float sz = imguiSize(f, size);
  ImFontBaked* baked = f->GetFontBaked(sz);
  const float ascent = baked ? baked->Ascent : sz * 0.8f;
  return (size * lineHeight - sz) * 0.5f + ascent;
}

namespace {

int digitsOnly(ImGuiInputTextCallbackData* data) {
  if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
    return (data->EventChar >= '0' && data->EventChar <= '9') ? 0 : 1;
  }
  return 0;
}

}  // namespace

bool numberField(const char* id, std::string* value, const NumberFieldStyle& o) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID gid = window->GetID(id);
  const bool focused = ImGui::GetActiveID() == gid;
  const bool hoveredBefore = GImGui->HoveredIdPreviousFrame == gid;
  pushFont(o.fontSize, o.fontWeight);
  const float glyph = glyphBoxHeight(o.fontSize, o.fontWeight);
  // Line box (line-height: normal ~ 1.2 for inputs) inside the vertical padding.
  const float padY = o.padY + (o.fontSize * 1.2f - glyph) * 0.5f;
  // text-align: center: pad horizontally so the current text is centred.
  const float textW = textSize(*value, o.fontSize, o.fontWeight).x;
  const float padX = std::max(2.0f, std::floor((o.width - 2.0f - textW) * 0.5f));
  // Sunken glass like textInput(): inputBg, input border (hover/focus), 3px focus ring.
  const float hoverT = tween(ImHashStr("hover", 0, gid), hoveredBefore || focused ? 1.0f : 0.0f, 140, Ease::Ease);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, o.rounding);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_Border,
                        focused ? setAlpha(t.accentText, 0.7f) : mix(t.inputBorderHover, t.inputBorder, hoverT));
  ImGui::PushStyleColor(ImGuiCol_FrameBg, t.inputBg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, t.inputBg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, t.inputBg);
  ImGui::PushStyleColor(ImGuiCol_Text, t.textPrimary);
  ImGui::SetNextItemWidth(o.width);
  if (value->size() > static_cast<size_t>(o.maxChars)) value->resize(static_cast<size_t>(o.maxChars));
  const bool changed = ImGui::InputText(id, value, ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_AutoSelectAll,
                                        digitsOnly);
  ImGui::PopStyleColor(5);
  ImGui::PopStyleVar(3);
  popFont();
  if (value->size() > static_cast<size_t>(o.maxChars)) value->resize(static_cast<size_t>(o.maxChars));
  if (ImGui::IsItemActive() != focused || ImGui::IsItemHovered() != hoveredBefore) requestRedraw();
  if (changed) requestRedraw();  // re-centre with the new width next frame
  const float ringT = tween(ImHashStr("ring", 0, gid), ImGui::IsItemActive() ? 1.0f : 0.0f, 140, Ease::Ease);
  if (ringT > 0) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    window->DrawList->AddRect(ImVec2(min.x - 1.5f, min.y - 1.5f), ImVec2(max.x + 1.5f, max.y + 1.5f), withAlpha(t.focusRing, ringT),
                              o.rounding + 1.5f, 3.0f);
  }
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return changed;
}

bool coloredGhostButton(std::string_view label, ImU32 color) {
  // Same metrics as button(): 34px, padding 0 14px, 13/550, radius 10.
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  if (color == t.danger) return button(label, ButtonOptions{ButtonVariant::DangerGhost});
  size_t hash = label.find("##");
  const std::string_view visible = hash == std::string_view::npos ? label : label.substr(0, hash);
  TextStyle ts = t.type.button;
  const float tw = textSize(visible, ts).x;
  const ImVec2 size(tw + 28 + 2, t.controlH);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID(label.data(), label.data() + label.size());
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const float hoverT = tween(id + 1, hovered ? 1.0f : 0.0f, 140, Ease::Ease);
  const float pressT = tween(id + 2, held ? 1.0f : 0.0f, 90, Ease::EaseOut);
  const float alpha = ImGui::GetStyle().Alpha;
  // A soft pill tinted with the label colour (dangerSoft for the red Delete).
  const ImU32 soft = color == t.danger ? t.dangerSoft : setAlpha(color, t.dark ? 0.20f : 0.12f);
  if (hoverT > 0) window->DrawList->AddRectFilled(bb.Min, bb.Max, withAlpha(soft, hoverT * alpha), t.radiusMd);
  if (pressT > 0) window->DrawList->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, pressT * alpha), t.radiusMd);
  ts.color = withAlpha(color, alpha);
  drawText(window->DrawList, ImVec2(std::round(bb.Min.x + 15), std::round(bb.Min.y + (size.y - lineBox(ts)) * 0.5f)), visible, ts);
  return pressed;
}

// The shared round buttons (widgets/button.hpp).
void drawRoundAccent(ImDrawList* dl, const ImRect& bb, ImGuiID id, const Press& p, float alpha) {
  drawRoundButton(dl, bb.Min, bb.Max, id, p.hovered, p.held, RoundButtonVariant::Primary, alpha);
}

void drawRoundSoft(ImDrawList* dl, const ImRect& bb, ImGuiID id, const Press& p, float alpha) {
  drawRoundButton(dl, bb.Min, bb.Max, id, p.hovered, p.held, RoundButtonVariant::Secondary, alpha);
}

void fadeVertices(ImDrawList* dl, int vtxStart, float alpha) {
  if (alpha >= 0.999f) return;
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) {
    ImU32& c = dl->VtxBuffer.Data[i].col;
    const ImU32 a = (c >> IM_COL32_A_SHIFT) & 0xFF;
    c = (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::lround(static_cast<float>(a) * alpha)) << IM_COL32_A_SHIFT);
  }
}

void drawRing(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float spread, ImU32 color) {
  if (spread <= 0 || ((color >> IM_COL32_A_SHIFT) & 0xFF) == 0) return;
  const float h = spread * 0.5f;
  dl->AddRect(ImVec2(min.x - h, min.y - h), ImVec2(max.x + h, max.y + h), color, rounding + h, spread);
}

int gridColumns(float avail, float minW, float gap) {
  return std::max(1, static_cast<int>(std::floor((avail + gap) / (minW + gap))));
}

std::string trimmed(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return std::string(s.substr(a, b - a));
}

void focusOnAppear(bool* pending) {
  if (pending && *pending) {
    ImGui::SetKeyboardFocusHere();
    *pending = false;
  }
}

}  // namespace shiba::ui::timers
