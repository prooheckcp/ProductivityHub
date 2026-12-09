#include "form_controls.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>

#include "../../widgets/util.hpp"
#include "calendar_format.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/logic/calendar_grid.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;

constexpr float kFont = 12.5f;
constexpr int kWeight = 550;

// The box every field draws: sunken glass, input border (hover darkens it),
// accent border + 3px focus ring while open.
void fieldBox(ImDrawList* dl, const ImRect& bb, bool focused, float alpha = 1.0f, float hover = 0.0f) {
  const Tokens& t = tokens();
  dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.inputBg, alpha), t.radiusMd);
  const ImU32 border = focused ? t.accentText : detail::lerpColor(t.inputBorder, t.inputBorderHover, hover);
  dl->AddRect(bb.Min, bb.Max, withAlpha(border, alpha), t.radiusMd, 1.0f);
  if (focused)
    dl->AddRect(ImVec2(bb.Min.x - 2.5f, bb.Min.y - 2.5f), ImVec2(bb.Max.x + 2.5f, bb.Max.y + 2.5f), t.focusRing,
                t.radiusMd + 2.5f, 3.0f);
}

bool parseYmd(const std::string& s, int* y, int* m, int* d) {
  return std::sscanf(s.c_str(), "%d-%d-%d", y, m, d) == 3;
}

std::string ymdOf(int y, int m0, int d) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m0 + 1, d);
  return buf;
}

// The month shown in an open date picker, per field id.
std::map<ImGuiID, std::pair<int, int>> g_pickerMonth;
// The text being typed into a time field, per field id.
std::map<ImGuiID, std::string> g_timeBuffers;

// "9:30", "09:30", "930", "9:30 PM", "9 pm" -> hour/minute.
bool parseTime(const std::string& s, int* hour, int* minute) {
  int digits[4];
  int n = 0;
  std::string lower;
  for (char c : s) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  int h = -1, m = 0;
  const size_t colon = lower.find(':');
  if (colon != std::string::npos) {
    if (std::sscanf(lower.c_str(), "%d:%d", &h, &m) < 1) return false;
  } else {
    for (char c : lower)
      if (std::isdigit(static_cast<unsigned char>(c)) && n < 4) digits[n++] = c - '0';
    if (n == 0) return false;
    if (n <= 2) {
      h = n == 1 ? digits[0] : digits[0] * 10 + digits[1];
    } else if (n == 3) {
      h = digits[0];
      m = digits[1] * 10 + digits[2];
    } else {
      h = digits[0] * 10 + digits[1];
      m = digits[2] * 10 + digits[3];
    }
  }
  const bool pm = lower.find('p') != std::string::npos;
  const bool am = lower.find('a') != std::string::npos;
  if (pm || am) {
    if (h < 1 || h > 12) return false;
    if (pm && h != 12) h += 12;
    if (am && h == 12) h = 0;
  }
  if (h < 0 || h > 23 || m < 0 || m > 59) return false;
  *hour = h;
  *minute = m;
  return true;
}

}  // namespace

bool formSelect(const char* idStr, int* current, const std::vector<std::string>& items, float width, bool disabled) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + width, window->DC.CursorPos.y + kFieldHeight));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  bool pressed = false;
  if (!disabled) pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  const std::string popupId = std::string("##formselect") + idStr;
  if (pressed) ImGui::OpenPopup(popupId.c_str());
  const bool open = ImGui::IsPopupOpen(popupId.c_str());
  const float alpha = disabled ? 0.55f : 1.0f;
  ImDrawList* dl = window->DrawList;
  fieldBox(dl, bb, open, alpha, detail::interaction(id, hovered, held).hover);
  const std::string label = *current >= 0 && *current < static_cast<int>(items.size()) ? items[static_cast<size_t>(*current)] : "";
  const float chevronX = bb.Max.x - 1 - 10.0f - 12.0f;
  drawText(dl, ImVec2(bb.Min.x + 11.0f, bb.Min.y + 9.0f), ellipsize(label, chevronX - 6 - bb.Min.x - 11.0f, kFont, kWeight),
           TextStyle{kFont, kWeight, withAlpha(t.textPrimary, alpha), 1.5f});
  drawIcon(dl, IconId::ChevronDown, ImVec2(chevronX, bb.Min.y + (kFieldHeight - 12.0f) * 0.5f), 12.0f,
           withAlpha(t.textTertiary, alpha));
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = width;
  ps.padding = ImVec2(4, 4);
  ps.rounding = 12.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    const float itemH = kFont * 1.5f + 12.0f;
    const float innerW = width - 2 - 8;
    ImDrawList* mdl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < items.size(); ++i) {
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const ImRect r(p, ImVec2(p.x + innerW, p.y + itemH));
      ImGui::PushID(static_cast<int>(i));
      const bool clicked = ImGui::InvisibleButton("##opt", r.GetSize());
      const bool h = ImGui::IsItemHovered();
      ImGui::PopID();
      const bool sel = static_cast<int>(i) == *current;
      if (sel) mdl->AddRectFilled(r.Min, r.Max, detail::styleAlpha(h ? t.accentSoftHover : t.accentSoft), t.radiusSm);
      else if (h) mdl->AddRectFilled(r.Min, r.Max, detail::styleAlpha(withAlpha(t.fillHover, 1.4f)), t.radiusSm);
      if (h) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      drawText(mdl, ImVec2(r.Min.x + 8.0f, r.Min.y + 6.0f), ellipsize(items[i], innerW - 16.0f - (sel ? 18.0f : 0.0f), kFont, kWeight),
               TextStyle{kFont, sel ? 600 : kWeight, sel ? t.accentText : t.textPrimary, 1.5f});
      if (sel) drawIcon(mdl, IconId::Check, ImVec2(r.Max.x - 8.0f - 13.0f, r.Min.y + (itemH - 13.0f) * 0.5f), 13.0f, t.accentText);
      if (clicked) {
        if (*current != static_cast<int>(i)) changed = true;
        *current = static_cast<int>(i);
        ImGui::CloseCurrentPopup();
        requestRedraw();
      }
    }
    detail::endPanelPopup();
  }
  return changed;
}

bool dateField(const char* idStr, std::string* ymd, float width) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + width, window->DC.CursorPos.y + kFieldHeight));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  const std::string popupId = std::string("##datepicker") + idStr;
  int y = 0, m = 0, d = 0;
  const bool hasValue = parseYmd(*ymd, &y, &m, &d);
  if (pressed) {
    ImGui::OpenPopup(popupId.c_str());
    const core::LocalTime now = core::toLocal(core::nowMs());
    g_pickerMonth[id] = hasValue ? std::make_pair(y, m - 1) : std::make_pair(now.year, now.month);
  }
  const bool open = ImGui::IsPopupOpen(popupId.c_str());
  ImDrawList* dl = window->DrawList;
  fieldBox(dl, bb, open, 1.0f, detail::interaction(id, hovered, held).hover);
  const std::string shown = hasValue ? dateInputDisplay(y, m - 1, d) : dateInputPlaceholder();
  drawText(dl, ImVec2(bb.Min.x + 11.0f, bb.Min.y + 9.0f), ellipsize(shown, width - 22 - 20, kFont, kWeight),
           TextStyle{kFont, kWeight, hasValue ? t.textPrimary : t.textTertiary, 1.5f});
  drawIcon(dl, IconId::Calendar, ImVec2(bb.Max.x - 11.0f - 14.0f, bb.Min.y + (kFieldHeight - 14.0f) * 0.5f), 14.0f,
           t.textTertiary);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = 236.0f;
  ps.padding = ImVec2(10, 10);
  ps.rounding = 12.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    auto& [py, pm] = g_pickerMonth[id];
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float innerW = ps.width - 2 - 20;
    const TimeMs monthStart = core::fromLocal(py, pm, 1);
    drawText(pdl, p0, formatViewTitle(cg::CalendarViewMode::Month, monthStart), t.type.subheading);
    // ‹ › month steps
    BoxStyle step;
    step.padding = ImVec2(0, 0);
    step.width = 24.0f;
    step.height = 22.0f;
    step.radius = t.radiusXs;
    step.fontSize = 15.0f;
    step.weight = 500;
    step.lineHeight = 1.0f;
    step.text = t.textSecondary;
    step.textHover = t.textPrimary;
    step.bgHover = t.fillHover;
    ImGui::SetCursorScreenPos(ImVec2(p0.x + innerW - 50.0f, p0.y - 1.0f));
    if (boxButton("##prev", "‹", step)) {
      if (--pm < 0) {
        pm = 11;
        --py;
      }
    }
    ImGui::SameLine(0, 2);
    if (boxButton("##next", "›", step)) {
      if (++pm > 11) {
        pm = 0;
        ++py;
      }
    }
    const float cell = innerW / 7.0f;
    float gy = p0.y + 28.0f;
    for (int i = 0; i < 7; ++i) {
      const std::string lbl = std::string(cg::kWeekdayLabels[static_cast<size_t>(i)]).substr(0, 2);
      const float w = textWidth(lbl, 10.5f, 600);
      drawText(pdl, ImVec2(std::round(p0.x + cell * static_cast<float>(i) + (cell - w) * 0.5f), gy), lbl,
               TextStyle{10.5f, 600, t.textTertiary, 1.5f, false, 0.0f, false, 0.0f, false, 1.0f, 0.3f});
    }
    gy += 20.0f;
    const TimeMs gridStart = cg::monthGridStart(monthStart);
    const TimeMs now = core::nowMs();
    for (int i = 0; i < 42; ++i) {
      const TimeMs day = cg::addDays(gridStart, i);
      const core::LocalTime dt = core::toLocal(day);
      const ImRect r(ImVec2(p0.x + cell * static_cast<float>(i % 7), gy + 26.0f * static_cast<float>(i / 7)),
                     ImVec2(p0.x + cell * static_cast<float>(i % 7 + 1), gy + 26.0f * static_cast<float>(i / 7 + 1)));
      ImGui::PushID(i);
      const Hit h = hitRect("##day", r);
      ImGui::PopID();
      const bool selected = hasValue && dt.year == y && dt.month == m - 1 && dt.day == d;
      const ImVec2 c = r.GetCenter();
      ImU32 col = dt.month == pm ? t.textPrimary : t.textTertiary;
      if (selected) {
        fillAccentSheen(pdl, ImVec2(c.x - 11, c.y - 11), ImVec2(c.x + 11, c.y + 11), 11.0f);
        col = t.accentContrast;
      } else if (h.hovered) {
        pdl->AddCircleFilled(c, 11.0f, t.fillHover, 24);
      }
      const bool isToday = !selected && cg::isToday(day, now);
      if (isToday) {
        pdl->AddCircle(c, 10.5f, t.accentText, 24, 1.0f);
        col = t.accentText;
      }
      if (h.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const std::string num = std::to_string(dt.day);
      const float w = textWidth(num, 12.0f, 550);
      drawText(pdl, ImVec2(std::round(c.x - w * 0.5f), c.y - 9.0f), num, TextStyle{12.0f, 550, col, 1.5f});
      if (h.pressed) {
        *ymd = ymdOf(dt.year, dt.month, dt.day);
        changed = true;
        ImGui::CloseCurrentPopup();
        requestRedraw();
      }
    }
    ImGui::SetCursorScreenPos(p0);
    ImGui::Dummy(ImVec2(innerW, gy + 26.0f * 6 - p0.y));
    detail::endPanelPopup();
  }
  return changed;
}

bool timeField(const char* idStr, std::string* hm, float width) {
  const ImGuiID id = ImGui::GetID(idStr);
  std::string& buf = g_timeBuffers[id];
  const bool active = ImGui::GetActiveID() == id;
  int h = 0, m = 0;
  if (!active && std::sscanf(hm->c_str(), "%d:%d", &h, &m) == 2) buf = timeInputDisplay(h, m);
  TextInputOptions o;
  o.width = width;
  bool changed = false;
  if (textInput(idStr, &buf, o)) {
    if (parseTime(buf, &h, &m)) {
      char out[8];
      std::snprintf(out, sizeof out, "%02d:%02d", h, m);
      if (*hm != out) {
        *hm = out;
        changed = true;
      }
    }
  }
  if (ImGui::IsItemDeactivated()) requestRedraw();  // re-format the shown text
  return changed;
}

bool numberField(const char* idStr, int* value, float width) {
  const ImGuiID id = ImGui::GetID(idStr);
  static std::map<ImGuiID, std::string> buffers;
  std::string& buf = buffers[id];
  if (ImGui::GetActiveID() != id) buf = std::to_string(*value);
  TextInputOptions o;
  o.width = width;
  o.flags = ImGuiInputTextFlags_CharsDecimal;
  if (textInput(idStr, &buf, o)) {
    // Number(''): 0. Number('abc'): NaN, which the form's `|| 1` turns into 1.
    *value = buf.empty() ? 0 : std::atoi(buf.c_str());
    return true;
  }
  return false;
}

}  // namespace shiba::ui::calendar
