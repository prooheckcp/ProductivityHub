#include "inputs.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "../widgets/util.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/modal.hpp"

namespace shiba::ui::rich {
namespace {

constexpr const char* kMonthsShort[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr const char* kMonthsLong[] = {"January", "February", "March",     "April",   "May",      "June",
                                       "July",    "August",   "September", "October", "November", "December"};

int caretToEndCallback(ImGuiInputTextCallbackData* data) {
  auto* pending = static_cast<bool*>(data->UserData);
  if (*pending) {
    data->CursorPos = data->BufTextLen;
    data->SelectionStart = data->SelectionEnd = data->BufTextLen;
    *pending = false;
  }
  return 0;
}

std::string hm12(const core::LocalTime& lt) {
  int h = lt.hour % 12;
  if (h == 0) h = 12;
  char buf[32];
  std::snprintf(buf, sizeof buf, "%d:%02d %s", h, lt.minute, lt.hour < 12 ? "AM" : "PM");
  return buf;
}

}  // namespace

std::string upperAscii(const std::string& s) {
  std::string out = s;
  for (char& c : out)
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return out;
}

std::string formatShortDateTime(TimeMs ms) {
  const core::LocalTime lt = core::toLocal(ms);
  return std::string(kMonthsShort[lt.month]) + " " + std::to_string(lt.day) + ", " + hm12(lt);
}

std::string formatShortDate(TimeMs ms) {
  const core::LocalTime lt = core::toLocal(ms);
  return std::string(kMonthsShort[lt.month]) + " " + std::to_string(lt.day);
}

std::string formatNumericDate(TimeMs ms) {
  const core::LocalTime lt = core::toLocal(ms);
  return std::to_string(lt.month + 1) + "/" + std::to_string(lt.day) + "/" + std::to_string(lt.year);
}

float inputHeight(const InputStyle& s) { return s.fontSize * s.lineHeight + 2 * s.padding.y + (s.border ? 2.0f : 0.0f); }

InputResult input(const char* idStr, std::string* value, const InputStyle& s) {
  InputResult r;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return r;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const bool wasActive = ImGui::GetActiveID() == id;
  ImGuiStorage* st = &window->StateStorage;
  // First frame drawn (or first after a gap): honour autoFocus.
  const ImGuiID seenKey = id + 0x51;
  const int frame = ImGui::GetFrameCount();
  const int lastSeen = st->GetInt(seenKey, -10);
  st->SetInt(seenKey, frame);
  static bool caretPending = false;
  if (s.autoFocus && lastSeen < frame - 1) {
    ImGui::SetKeyboardFocusHere();
    if (s.caretToEnd) caretPending = true;
    requestRedraw();
  }
  const bool enter = wasActive && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
  r.escaped = wasActive && ImGui::IsKeyPressed(ImGuiKey_Escape, false);

  pushFont(s.fontSize, s.weight);
  const float glyph = glyphBoxHeight(s.fontSize, s.weight);
  const float padY = s.padding.y + (s.fontSize * s.lineHeight - glyph) * 0.5f;
  const float borderW = s.border ? 1.0f : 0.0f;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(s.padding.x + borderW, padY + borderW));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, s.rounding);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  const ImU32 bg = s.transparent ? 0 : (s.background ? s.background : t.inputBg);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, bg);
  ImGui::PushStyleColor(ImGuiCol_Text, s.textColor ? s.textColor : t.textPrimary);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, t.textTertiary);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, 0);
  const float w = s.width > 0 ? s.width : std::max(10.0f, ImGui::GetContentRegionAvail().x);
  ImGuiInputTextFlags flags = s.flags;
  bool* cb = nullptr;
  if (caretPending) {
    flags |= ImGuiInputTextFlags_CallbackAlways;
    cb = &caretPending;
  }
  if (s.multiline) {
    const float h = s.height > 0 ? s.height : s.fontSize * s.lineHeight * 3 + 2 * s.padding.y + 2 * borderW;
    if (s.wordWrap) flags |= ImGuiInputTextFlags_WordWrap;
    r.changed = ImGui::InputTextMultiline(idStr, value, ImVec2(w, h), flags, cb ? caretToEndCallback : nullptr, cb);
  } else {
    ImGui::SetNextItemWidth(w);
    r.changed = ImGui::InputTextWithHint(idStr, s.placeholder ? s.placeholder : "", value, flags,
                                         cb ? caretToEndCallback : nullptr, cb);
  }
  ImGui::PopStyleColor(6);
  ImGui::PopStyleVar(3);
  popFont();
  // Multiline hint: ImGui has none, draw the placeholder ourselves.
  if (s.multiline && s.placeholder && value->empty() && !ImGui::IsItemActive()) {
    const ImVec2 min = ImGui::GetItemRectMin();
    drawText(window->DrawList, ImVec2(min.x + s.padding.x + borderW, min.y + s.padding.y + borderW), s.placeholder,
             TextStyle{s.fontSize, s.weight, t.textTertiary, s.lineHeight});
  }
  r.active = ImGui::IsItemActive();
  r.deactivated = ImGui::IsItemDeactivated();
  r.submitted = enter && !s.multiline;
  if (r.active != wasActive) requestRedraw();
  const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
  const bool hovered = ImGui::IsItemHovered();
  // Sunken glass: hairline input border, hover darkens it, focus = accent border + 3px ring.
  const float focusT = tween(id + 0x7a, r.active ? 1.0f : 0.0f, 140, Ease::Ease);
  const float hoverT = tween(id + 0x7b, hovered ? 1.0f : 0.0f, 140, Ease::Ease);
  if (s.border) {
    ImU32 bc = s.borderColor ? s.borderColor : detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT);
    if (!s.borderColor && s.focusOutline) bc = detail::lerpColor(bc, t.accentText, focusT);
    window->DrawList->AddRect(min, max, bc, s.rounding, 1.0f);
  }
  if (focusT > 0.01f && s.focusOutline)
    window->DrawList->AddRect(ImVec2(min.x - 2.5f, min.y - 2.5f), ImVec2(max.x + 2.5f, max.y + 2.5f),
                              withAlpha(t.focusRing, focusT), s.rounding + 2.5f, 3.0f);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return r;
}

float nativeSelectWidth(const std::vector<std::string>& items, const SelectStyle& s) {
  float w = 0;
  for (const auto& it : items) w = std::max(w, textSize(it, s.fontSize, s.weight).x);
  return w + 2 * s.padding.x + 2 + 18.0f;  // border + arrow
}

bool nativeSelect(const char* idStr, int* current, const std::vector<std::string>& items, const SelectStyle& s) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  const float w = s.width > 0 ? s.width : nativeSelectWidth(items, s);
  const float h = s.fontSize * 1.5f + 2 * s.padding.y + 2;
  const ImVec2 pos = window->DC.CursorPos;
  const ImRect bb(pos, ImVec2(pos.x + w, pos.y + h));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID("##box");
  bool changed = false;
  if (ImGui::ItemAdd(bb, id)) {
    bool hovered = false, held = false;
    if (ImGui::ButtonBehavior(bb, id, &hovered, &held)) ImGui::OpenPopup("##options");
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = window->DrawList;
    const bool open = ImGui::IsPopupOpen("##options");
    const detail::Interaction ia = detail::interaction(id, hovered, held);
    dl->AddRectFilled(bb.Min, bb.Max, t.inputBg, t.radiusMd);
    if (ia.hover > 0.01f) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillHover, ia.hover), t.radiusMd);
    dl->AddRect(bb.Min, bb.Max, open ? t.accentText : detail::lerpColor(t.inputBorder, t.inputBorderHover, ia.hover),
                t.radiusMd, 1.0f);
    if (open)
      dl->AddRect(ImVec2(bb.Min.x - 2.5f, bb.Min.y - 2.5f), ImVec2(bb.Max.x + 2.5f, bb.Max.y + 2.5f), t.focusRing,
                  t.radiusMd + 2.5f, 3.0f);
    const std::string label = (*current >= 0 && *current < static_cast<int>(items.size())) ? items[*current] : "";
    drawText(dl, ImVec2(bb.Min.x + 1 + s.padding.x, bb.Min.y + 1 + s.padding.y),
             ellipsize(label, w - 2 * s.padding.x - 20, s.fontSize, s.weight), TextStyle{s.fontSize, s.weight, t.textPrimary, 1.5f});
    drawChevron(dl, ImVec2(bb.Max.x - 8 - 12, bb.Min.y + (h - 12) * 0.5f), 12.0f, t.textTertiary, 0);
    detail::PanelStyle ps;
    ps.width = std::max(w, 140.0f);
    ps.padding = ImVec2(4, 4);
    ps.rounding = 12.0f;
    if (detail::beginPanelPopup("##options", ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
      for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        ImGui::PushID(i);
        const float rowH = s.fontSize * 1.5f + 12;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 q(p.x + ps.width - 2 * ps.padding.x, p.y + rowH);
        if (ImGui::InvisibleButton("##opt", ImVec2(q.x - p.x, rowH))) {
          if (*current != i) changed = true;
          *current = i;
          ImGui::CloseCurrentPopup();
        }
        const bool hov = ImGui::IsItemHovered();
        const bool sel = *current == i;
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        if (sel) pdl->AddRectFilled(p, q, detail::styleAlpha(hov ? t.accentSoftHover : t.accentSoft), t.radiusSm);
        else if (hov) pdl->AddRectFilled(p, q, detail::styleAlpha(withAlpha(t.fillHover, 1.4f)), t.radiusSm);
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        TextStyle os{s.fontSize, sel ? std::max(s.weight, 600) : s.weight, sel ? t.accentText : t.textPrimary, 1.5f};
        drawText(pdl, ImVec2(p.x + 10, p.y + 6), items[i], os);
        if (sel) drawIcon(pdl, IconId::Check, ImVec2(q.x - 8 - 13, p.y + (rowH - 13) * 0.5f), 13.0f, t.accentText);
        ImGui::PopID();
      }
      detail::endPanelPopup();
    }
  }
  ImGui::PopID();
  if (changed) requestRedraw();
  return changed;
}

float ghostDangerButtonWidth(const char* label) { return textSize(detail::visibleLabel(label), 13.0f, 550).x + 28 + 2; }

bool ghostDangerButton(const char* label) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const std::string_view text = detail::visibleLabel(label);
  const ImVec2 size(ghostDangerButtonWidth(label), 13.0f * 1.4f + 14 + 2);
  const ImVec2 pos = window->DC.CursorPos;
  const ImGuiID id = window->GetID(label);
  const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  // Ghost button in the danger tone: a danger-soft pill eases in on hover, darker on press.
  const detail::Interaction ia = detail::interaction(id, hovered, held);
  ImDrawList* dl = window->DrawList;
  const ImVec2 min = bb.Min, max = bb.Max;
  if (ia.hover > 0.01f) dl->AddRectFilled(min, max, withAlpha(t.dangerSoft, ia.hover), t.radiusMd);
  if (ia.press > 0.01f) dl->AddRectFilled(min, max, withAlpha(t.dangerSoft, ia.press), t.radiusMd);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  TextStyle ls = t.type.button;
  ls.color = t.danger;
  drawText(dl, ImVec2(min.x + 15, std::round(min.y + (size.y - lineBox(ls)) * 0.5f)), text, ls);
  return pressed;
}

void drawChevron(ImDrawList* dl, ImVec2 topLeft, float size, ImU32 color, float degrees) {
  const int start = dl->VtxBuffer.Size;
  drawIcon(dl, IconId::ChevronDown, topLeft, size, color);
  if (std::fabs(degrees) > 0.01f)
    rotateVertices(dl, start, ImVec2(topLeft.x + size * 0.5f, topLeft.y + size * 0.5f), degrees * 3.14159265f / 180.0f);
}

BoxState boxButton(const char* idStr, ImVec2 min, ImVec2 max) {
  BoxState b;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(min, max);
  if (!ImGui::ItemAdd(bb, id)) return b;
  b.clicked = ImGui::ButtonBehavior(bb, id, &b.hovered, &b.held, ImGuiButtonFlags_PressedOnClickRelease);
  b.doubleClicked = b.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
  return b;
}

void drawStrike(ImDrawList* dl, ImVec2 topLeft, float width, float fontSize, float lineHeight, ImU32 color) {
  const float y = std::round(topLeft.y + fontSize * lineHeight * 0.5f + fontSize * 0.06f) + 0.5f;
  dl->AddLine(ImVec2(topLeft.x, y), ImVec2(topLeft.x + width, y), color, std::max(1.0f, fontSize / 14.0f));
}

// ---- Date / datetime picker ---------------------------------------------------

bool dateTimeField(const char* idStr, std::optional<TimeMs>* value, bool withTime, const InputStyle& s) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  const float w = s.width > 0 ? s.width : ImGui::GetContentRegionAvail().x;
  const float h = inputHeight(s);
  const ImVec2 pos = window->DC.CursorPos;
  const ImRect bb(pos, ImVec2(pos.x + w, pos.y + h));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID("##field");
  bool changed = false;
  if (!ImGui::ItemAdd(bb, id)) {
    ImGui::PopID();
    return false;
  }
  bool hovered = false, held = false;
  ImGuiStorage* st = &window->StateStorage;
  const ImGuiID viewKey = window->GetID("##view");
  if (ImGui::ButtonBehavior(bb, id, &hovered, &held)) {
    const core::LocalTime base = core::toLocal(value->value_or(core::nowMs()));
    st->SetInt(viewKey, base.year * 12 + base.month);
    ImGui::OpenPopup("##picker");
  }
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImDrawList* dl = window->DrawList;
  const bool open = ImGui::IsPopupOpen("##picker");
  const detail::Interaction ia = detail::interaction(id, hovered, held);
  dl->AddRectFilled(bb.Min, bb.Max, t.inputBg, s.rounding);
  dl->AddRect(bb.Min, bb.Max, open ? t.accentText : detail::lerpColor(t.inputBorder, t.inputBorderHover, ia.hover),
              s.rounding, 1.0f);
  if (open)
    dl->AddRect(ImVec2(bb.Min.x - 2.5f, bb.Min.y - 2.5f), ImVec2(bb.Max.x + 2.5f, bb.Max.y + 2.5f), t.focusRing,
                s.rounding + 2.5f, 3.0f);
  std::string shown;
  if (*value) {
    const core::LocalTime lt = core::toLocal(**value);
    char buf[64];
    if (withTime) {
      int hh = lt.hour % 12;
      if (hh == 0) hh = 12;
      std::snprintf(buf, sizeof buf, "%02d/%02d/%04d, %02d:%02d %s", lt.month + 1, lt.day, lt.year, hh, lt.minute,
                    lt.hour < 12 ? "AM" : "PM");
    } else {
      std::snprintf(buf, sizeof buf, "%02d/%02d/%04d", lt.month + 1, lt.day, lt.year);
    }
    shown = buf;
  } else {
    shown = withTime ? "mm/dd/yyyy, --:-- --" : "mm/dd/yyyy";
  }
  drawText(dl, ImVec2(bb.Min.x + 1 + s.padding.x, bb.Min.y + 1 + s.padding.y), shown,
           TextStyle{s.fontSize, s.weight, *value ? t.textPrimary : t.textTertiary, s.lineHeight});
  drawIcon(dl, IconId::Calendar, ImVec2(bb.Max.x - 10 - 14, bb.Min.y + (h - 14) * 0.5f), 14.0f, t.textTertiary);

  detail::PanelStyle ps;
  ps.width = 252.0f;
  ps.padding = ImVec2(10, 10);
  ps.rounding = 12.0f;
  if (detail::beginPanelPopup("##picker", ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    int view = st->GetInt(viewKey, 0);
    const int vy = view / 12, vm = view % 12;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float innerW = ps.width - 2 * ps.padding.x;
    TextStyle hs = t.type.subheading;
    drawText(pdl, ImVec2(p0.x + 4, p0.y + 2), std::string(kMonthsLong[vm]) + " " + std::to_string(vy), hs);
    auto navBtn = [&](const char* nid, float x, float deg, int delta) {
      ImGui::SetCursorScreenPos(ImVec2(x, p0.y));
      if (ImGui::InvisibleButton(nid, ImVec2(24, 24))) {
        st->SetInt(viewKey, view + delta);
        requestRedraw();
      }
      const bool hv = ImGui::IsItemHovered();
      if (hv) pdl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), t.fillHover, t.radiusSm);
      drawChevron(pdl, ImVec2(x + 5, p0.y + 5), 14.0f, t.textSecondary, deg);
    };
    navBtn("##prev", p0.x + innerW - 52, 90.0f, -1);
    navBtn("##next", p0.x + innerW - 24, -90.0f, 1);
    float y = p0.y + 30;
    const float cell = innerW / 7.0f;
    const char* wd[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    for (int i = 0; i < 7; ++i) {
      const float tw = textSize(wd[i], 11.0f, 600).x;
      TextStyle ws = t.type.label;
      ws.uppercase = false;
      ws.letterSpacing = 0;
      drawText(pdl, ImVec2(std::round(p0.x + cell * i + (cell - tw) * 0.5f), y), wd[i], ws);
    }
    y += 20;
    const int firstDow = core::toLocal(core::fromLocal(vy, vm, 1)).weekday;
    const int days = core::daysInLocalMonth(vy, vm);
    const core::LocalTime today = core::toLocal(core::nowMs());
    const std::optional<core::LocalTime> sel = *value ? std::optional(core::toLocal(**value)) : std::nullopt;
    for (int d = 1; d <= days; ++d) {
      const int idx = firstDow + d - 1;
      const ImVec2 c0(p0.x + cell * (idx % 7), y + 30.0f * (idx / 7));
      ImGui::SetCursorScreenPos(c0);
      ImGui::PushID(d);
      const bool clicked = ImGui::InvisibleButton("##d", ImVec2(cell, 28));
      const bool hv = ImGui::IsItemHovered();
      ImGui::PopID();
      const bool isSel = sel && sel->year == vy && sel->month == vm && sel->day == d;
      const bool isToday = today.year == vy && today.month == vm && today.day == d;
      const ImVec2 cc(c0.x + cell * 0.5f, c0.y + 14);
      if (isSel) fillAccentSheen(pdl, ImVec2(cc.x - 13, cc.y - 13), ImVec2(cc.x + 13, cc.y + 13), 13.0f);
      else if (hv) pdl->AddCircleFilled(cc, 13, t.fillHover);
      if (isToday && !isSel) pdl->AddCircle(cc, 12.5f, t.accentText, 0, 1.0f);
      const std::string ds = std::to_string(d);
      TextStyle dsS{12.5f, isSel || isToday ? 600 : 500, isSel ? t.accentContrast : (isToday ? t.accentText : t.textPrimary), 1.5f};
      dsS.tabular = true;
      const float tw = textSize(ds, dsS).x;
      drawText(pdl, ImVec2(std::round(cc.x - tw * 0.5f), c0.y + 4), ds, dsS);
      if (clicked) {
        const int hh = sel ? sel->hour : (withTime ? 12 : 0);
        const int mm = sel ? sel->minute : 0;
        *value = core::fromLocal(vy, vm, d, withTime ? hh : 0, withTime ? mm : 0);
        changed = true;
        if (!withTime) ImGui::CloseCurrentPopup();
      }
    }
    const int rows = (firstDow + days + 6) / 7;
    y += 30.0f * rows + 6;
    if (withTime) {
      // Time row: hour : minute AM/PM
      ImGui::SetCursorScreenPos(ImVec2(p0.x, y));
      const core::LocalTime cur = core::toLocal(value->value_or(core::fromLocal(today.year, today.month, today.day, 12, 0)));
      int h12 = cur.hour % 12;
      if (h12 == 0) h12 = 12;
      std::string hs = std::to_string(h12), ms = (cur.minute < 10 ? "0" : "") + std::to_string(cur.minute);
      InputStyle is;
      is.fontSize = 13.0f;
      is.padding = ImVec2(8, 5);
      is.width = 44;
      is.flags = ImGuiInputTextFlags_CharsDecimal;
      const InputResult rh = input("##hh", &hs, is);
      ImGui::SameLine(0, 6);
      text(":", TextStyle{13.0f, 600, t.textTertiary, 1.5f});
      ImGui::SameLine(0, 6);
      const InputResult rm = input("##mm", &ms, is);
      ImGui::SameLine(0, 8);
      const bool pm = cur.hour >= 12;
      const ImVec2 ap = ImGui::GetCursorScreenPos();
      const ImVec2 asz(44, inputHeight(is));
      const bool toggled = ImGui::InvisibleButton("##ampm", asz);
      {
        const detail::Interaction ia = detail::interaction(ImGui::GetItemID(), ImGui::IsItemHovered(), ImGui::IsItemActive());
        const ImVec2 aq(ap.x + asz.x, ap.y + asz.y);
        pdl->AddRectFilled(ap, aq, detail::lerpColor(t.controlBg, t.controlBgHover, ia.hover), t.radiusMd);
        if (ia.press > 0.01f) pdl->AddRectFilled(ap, aq, withAlpha(t.fillPressed, ia.press), t.radiusMd);
        pdl->AddRect(ap, aq, t.inputBorder, t.radiusMd, 1.0f);
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        TextStyle bs = t.type.button;
        const char* lbl = pm ? "PM" : "AM";
        const float bw = textSize(lbl, bs).x;
        drawText(pdl, ImVec2(std::round(ap.x + (asz.x - bw) * 0.5f), std::round(ap.y + (asz.y - lineBox(bs)) * 0.5f)), lbl, bs);
      }
      if (rh.changed || rm.changed || toggled) {
        int nh = std::clamp(std::atoi(hs.c_str()), 1, 12) % 12;
        const int nm = std::clamp(std::atoi(ms.c_str()), 0, 59);
        bool nowPm = toggled ? !pm : pm;
        if (nowPm) nh += 12;
        *value = core::fromLocal(cur.year, cur.month, cur.day, nh, nm);
        changed = true;
      }
      y += inputHeight(is) + 8;
    }
    ImGui::SetCursorScreenPos(ImVec2(p0.x, y));
    auto link = [&](const char* label, float x) {
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      const ImVec2 sz = textSize(label, 12.5f, 600);
      const bool c = ImGui::InvisibleButton(label, ImVec2(sz.x + 8, sz.y + 4));
      const bool lh = ImGui::IsItemHovered();
      if (lh) pdl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), t.accentSoft, t.radiusXs);
      drawText(pdl, ImVec2(x + 4, y + 2), label, TextStyle{12.5f, 600, t.accentText, 1.2f});
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      return c;
    };
    if (link("Clear", p0.x)) {
      value->reset();
      changed = true;
      ImGui::CloseCurrentPopup();
    }
    if (link(withTime ? "Now" : "Today", p0.x + innerW - 50)) {
      const TimeMs n = core::nowMs();
      *value = withTime ? n : core::startOfLocalDay(n);
      changed = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SetCursorScreenPos(ImVec2(p0.x, y + 22));
    ImGui::Dummy(ImVec2(innerW, 0));
    detail::endPanelPopup();
  }
  ImGui::PopID();
  if (changed) requestRedraw();
  return changed;
}

void ensureModalClosed(const std::string& title, const char* id) {
  bool closed = false;
  ModalOptions o;
  o.id = id;
  beginModal(title, &closed, o);
}

Confirm confirm(const std::string& title, const std::string& description, bool* open, const std::string& confirmLabel,
                bool danger) {
  if (!*open) return Confirm::None;
  const ConfirmResult r = confirmDialog(title, description, open, confirmLabel, danger);
  if (!*open) {
    bool closed = false;
    confirmDialog(title, description, &closed, confirmLabel, danger);
  }
  return r == ConfirmResult::Confirmed ? Confirm::Confirmed : r == ConfirmResult::Cancelled ? Confirm::Cancelled : Confirm::None;
}

}  // namespace shiba::ui::rich
