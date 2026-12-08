#include "screens/timers/controls.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"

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

namespace {

float digitCell(float size, int weight) {
  float w = 0;
  for (char c = '0'; c <= '9'; ++c) w = std::max(w, textSize(std::string_view(&c, 1), size, weight).x);
  return w;
}

}  // namespace

float tabularWidth(std::string_view s, float size, int weight) {
  const float cell = digitCell(size, weight);
  float w = 0;
  size_t i = 0;
  while (i < s.size()) {
    if (std::isdigit(static_cast<unsigned char>(s[i]))) {
      w += cell;
      ++i;
    } else {
      size_t j = i;
      while (j < s.size() && !std::isdigit(static_cast<unsigned char>(s[j]))) ++j;
      w += textSize(s.substr(i, j - i), size, weight).x;
      i = j;
    }
  }
  return w;
}

float drawTabular(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style) {
  const float cell = digitCell(style.size, style.weight);
  float x = topLeft.x;
  size_t i = 0;
  while (i < s.size()) {
    if (std::isdigit(static_cast<unsigned char>(s[i]))) {
      const std::string_view d = s.substr(i, 1);
      const float dw = textSize(d, style.size, style.weight).x;
      drawText(dl, ImVec2(std::round(x + (cell - dw) * 0.5f), topLeft.y), d, style);
      x += cell;
      ++i;
    } else {
      size_t j = i;
      while (j < s.size() && !std::isdigit(static_cast<unsigned char>(s[j]))) ++j;
      x += drawText(dl, ImVec2(x, topLeft.y), s.substr(i, j - i), style);
      i = j;
    }
  }
  return x - topLeft.x;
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
  pushFont(o.fontSize, o.fontWeight);
  const float glyph = glyphBoxHeight(o.fontSize, o.fontWeight);
  // Line box (line-height: normal ~ 1.2 for inputs) inside the vertical padding.
  const float padY = o.padY + (o.fontSize * 1.2f - glyph) * 0.5f;
  // text-align: center: pad horizontally so the current text is centred.
  const float textW = textSize(*value, o.fontSize, o.fontWeight).x;
  const float padX = std::max(2.0f, std::floor((o.width - 2.0f - textW) * 0.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, o.rounding);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  ImGui::PushStyleColor(ImGuiCol_Border, focused ? t.accent : t.border);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, t.surface);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, t.surface);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, t.surface);
  ImGui::PushStyleColor(ImGuiCol_Text, t.textPrimary);
  ImGui::SetNextItemWidth(o.width);
  if (value->size() > static_cast<size_t>(o.maxChars)) value->resize(static_cast<size_t>(o.maxChars));
  const bool changed = ImGui::InputText(id, value, ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_AutoSelectAll,
                                        digitsOnly);
  ImGui::PopStyleColor(5);
  ImGui::PopStyleVar(3);
  popFont();
  if (value->size() > static_cast<size_t>(o.maxChars)) value->resize(static_cast<size_t>(o.maxChars));
  if (ImGui::IsItemActive() != focused) requestRedraw();
  if (changed) requestRedraw();  // re-centre with the new width next frame
  if (ImGui::IsItemActive()) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    window->DrawList->AddRect(ImVec2(min.x - 2, min.y - 2), ImVec2(max.x + 2, max.y + 2), setAlpha(t.accent, 0.4f),
                              o.rounding + 2, 2.0f);
  }
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return changed;
}

bool coloredGhostButton(std::string_view label, ImU32 color) {
  // .btn metrics (Button.css): padding 7px 14px, 13px / 550, line-height 1.4, radius 10.
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  size_t hash = label.find("##");
  const std::string_view visible = hash == std::string_view::npos ? label : label.substr(0, hash);
  const float tw = textSize(visible, 13.0f, 550).x;
  const ImVec2 size(tw + 28 + 2, 13.0f * 1.4f + 14 + 2);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID(label.data(), label.data() + label.size());
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  const float lift = tween(id, hovered && !held ? -2.0f : 0.0f, 160, Ease::Spring);
  const float hoverT = tween(id + 1, hovered ? 1.0f : 0.0f, 120, Ease::Ease);
  const float alpha = ImGui::GetStyle().Alpha;
  const ImVec2 min(bb.Min.x, bb.Min.y + lift), max(bb.Max.x, bb.Max.y + lift);
  if (hoverT > 0) {
    Shadow sh = t.shadowMd;
    sh.color = withAlpha(sh.color, hoverT * alpha);
    drawShadow(window->DrawList, min, max, 10.0f, sh);
    window->DrawList->AddRectFilled(min, max, withAlpha(t.surfaceHover, hoverT * alpha), 10.0f);
  }
  drawText(window->DrawList, ImVec2(min.x + 15, min.y + 8), visible, TextStyle{13.0f, 550, withAlpha(color, alpha), 1.4f});
  return pressed;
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
