// Port of features/calendar/CalendarSidebar.tsx + CalendarSidebar.css. Only
// what shows on the grid lives here; connecting Google sits behind the header
// button instead.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/form.hpp"

namespace shiba::ui::calendar {
namespace {

constexpr float kRowH = 6.0f + 12.5f * 1.5f;  // padding 3px 4px around the 12.5px name
constexpr float kSwatch = 15.0f;

std::map<std::string, bool> g_pickingColor;
bool g_adding = false;
bool g_focusInput = false;
std::string g_newName;
std::string g_newColor = core::kDefaultCalendarColor;

void sectionTitle(const char* title) {
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  const ImVec2 p = w->DC.CursorPos;
  TextStyle ls = tokens().type.label;  // small caps, tracked
  ls.lineHeight = 1.5f;
  drawText(w->DrawList, p, title, ls);
  ImGui::Dummy(ImVec2(1, 11.0f * 1.5f));
  gap(7);
}

// Wrapping row of palette swatches. Returns the picked key, or "".
std::string swatches(const char* id, ImVec2 start, float width, const std::string& active, float* heightOut) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const auto& colors = core::calendarColors();
  const int perRow = std::max(1, static_cast<int>((width + 4.0f) / (kSwatch + 4.0f)));
  std::string picked;
  ImGui::PushID(id);
  for (size_t i = 0; i < colors.size(); ++i) {
    const int r = static_cast<int>(i) / perRow;
    const int c = static_cast<int>(i) % perRow;
    const ImVec2 mn(start.x + static_cast<float>(c) * (kSwatch + 4.0f), start.y + static_cast<float>(r) * (kSwatch + 4.0f));
    const ImRect rr(mn, ImVec2(mn.x + kSwatch, mn.y + kSwatch));
    ImGui::PushID(static_cast<int>(i));
    const Hit h = hitRect("##sw", rr);
    ImGui::PopID();
    drawSwatch(dl, mn, kSwatch, hex(colors[i].hex), active == colors[i].key);
    if (h.hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      tooltip(colors[i].label);
    }
    if (h.pressed) picked = colors[i].key;
  }
  ImGui::PopID();
  const int rows = (static_cast<int>(colors.size()) + perRow - 1) / perRow;
  *heightOut = static_cast<float>(rows) * kSwatch + static_cast<float>(rows - 1) * 4.0f;
  return picked;
}

// One row: visibility checkbox, name (opens the colour picker), delete.
void calendarRow(const CalendarCollection& calendar, bool deletable, const SidebarActions& a) {
  const Tokens& t = tokens();
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  ImDrawList* dl = w->DrawList;
  const ImVec2 p = w->DC.CursorPos;
  const float width = ImGui::GetContentRegionAvail().x;
  const bool picking = g_pickingColor[calendar.id];
  const float pickerH = picking ? 5.0f + (2 * kSwatch + 4.0f) + 3.0f : 0.0f;
  // margin: 0 -4px
  const ImRect row(ImVec2(p.x - 4.0f, p.y), ImVec2(p.x + width + 4.0f, p.y + kRowH + pickerH));
  ImGui::PushID(calendar.id.c_str());
  const bool rowHovered = ImGui::IsWindowHovered() && row.Contains(ImGui::GetIO().MousePos);
  const float rowT = tween(ImGui::GetID("##row-hover"), rowHovered ? 1.0f : 0.0f, 120, Ease::Ease);
  if (rowT > 0.01f) dl->AddRectFilled(row.Min, row.Max, withAlpha(t.fillHover, rowT), t.radiusSm);

  const ImU32 color = paletteColor(calendar.color);
  const float cy = p.y + kRowH * 0.5f;
  // Checkbox
  const ImRect check(ImVec2(p.x, std::round(cy - 7.5f)), ImVec2(p.x + 15.0f, std::round(cy - 7.5f) + 15.0f));
  const Hit ch = hitRect("##check", check);
  if (calendar.visible) {
    dl->AddRectFilled(check.Min, check.Max, color, 4.5f);
    drawInnerHighlight(dl, check.Min, check.Max, 4.5f, t.glassHighlight);
    drawIcon(dl, IconId::Check, ImVec2(check.Min.x + 2.0f, check.Min.y + 2.0f), 11.0f, IM_COL32_WHITE);  // on the calendar colour
  } else {
    dl->AddRectFilled(check.Min, check.Max, t.inputBg, 4.5f);
    dl->AddRect(ImVec2(check.Min.x + 0.75f, check.Min.y + 0.75f), ImVec2(check.Max.x - 0.75f, check.Max.y - 0.75f), color, 4.0f, 1.5f);
  }
  if (ch.hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const std::string tip = (calendar.visible ? "Hide " : "Show ") + calendar.name;
    tooltip(tip.c_str());
  }
  if (ch.pressed && a.onToggleVisible) a.onToggleVisible(calendar, !calendar.visible);

  // Name button
  const float nameX = check.Max.x + 8.0f;
  const float delW = deletable ? 20.0f + 8.0f : 0.0f;
  const ImRect nameR(ImVec2(nameX, p.y + 3.0f), ImVec2(p.x + width - delW, p.y + kRowH - 3.0f));
  const Hit nh = hitRect("##name", nameR);
  if (nh.hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tooltip("Change colour");
  }
  if (nh.pressed) {
    g_pickingColor[calendar.id] = !picking;
    requestRedraw();
  }
  float tagW = 0.0f;
  const char* tagText = "VIEW ONLY";
  if (calendar.readOnly) tagW = spacedTextWidth(tagText, 9.5f, 650, 0.03f) + 10.0f + 2.0f;
  const float nameMax = std::max(0.0f, nameR.GetWidth() - (tagW > 0 ? tagW + 6.0f : 0.0f));
  const std::string name = ellipsize(calendar.name, nameMax, 12.5f, 550);
  const float nw = drawText(dl, ImVec2(nameX, p.y + 3.0f), name, TextStyle{12.5f, 550, t.textPrimary, 1.5f});
  if (calendar.readOnly) {
    const float th = 9.5f * 1.5f + 2.0f + 2.0f;
    const ImVec2 mn(nameX + nw + 6.0f, std::round(cy - th * 0.5f));
    const ImVec2 mx(mn.x + tagW, mn.y + th);
    dl->AddRectFilled(mn, mx, t.fillSubtle, t.radiusXs);
    drawSpacedText(dl, ImVec2(mn.x + 6.0f, mn.y + 2.0f), tagText, TextStyle{9.5f, 650, t.textSecondary, 1.5f}, 0.03f);
  }

  // Delete: hidden until the row is hovered so the list stays quiet.
  if (deletable) {
    const ImRect del(ImVec2(p.x + width - 20.0f, std::round(cy - 10.0f)), ImVec2(p.x + width, std::round(cy - 10.0f) + 20.0f));
    const Hit dh = hitRect("##delete", del);
    if (rowHovered || dh.hovered) {
      if (dh.hovered) {
        dl->AddRectFilled(del.Min, del.Max, t.dangerSoft, t.radiusXs);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        tooltip("Delete calendar");
      }
      drawIcon(dl, IconId::Trash, ImVec2(del.Min.x + 3.5f, del.Min.y + 3.5f), 13.0f, dh.hovered ? t.danger : t.textTertiary);
    }
    if (dh.pressed && a.onDeleteCalendar) a.onDeleteCalendar(calendar);
  }

  if (picking) {
    float h = 0;
    const std::string picked =
        swatches("##colors", ImVec2(p.x + 23.0f, p.y + kRowH + 5.0f), width - 23.0f, calendar.color, &h);
    if (!picked.empty()) {
      if (a.onChangeColor) a.onChangeColor(calendar, picked);
      g_pickingColor[calendar.id] = false;
      requestRedraw();
    }
  }
  ImGui::PopID();
  ImGui::Dummy(ImVec2(width, row.GetHeight()));
}

void staticRow(const char* id, const char* label, IconId icon, const char* colorKey, bool on, const char* hideTip,
               const char* showTip, const std::function<void(bool)>& onToggle) {
  const Tokens& t = tokens();
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  ImDrawList* dl = w->DrawList;
  const ImVec2 p = w->DC.CursorPos;
  const float width = ImGui::GetContentRegionAvail().x;
  const ImRect row(ImVec2(p.x - 4.0f, p.y), ImVec2(p.x + width + 4.0f, p.y + kRowH));
  const bool rowHov = ImGui::IsWindowHovered() && row.Contains(ImGui::GetIO().MousePos);
  const float rowT = tween(ImGui::GetID((std::string(id) + "-hover").c_str()), rowHov ? 1.0f : 0.0f, 120, Ease::Ease);
  if (rowT > 0.01f) dl->AddRectFilled(row.Min, row.Max, withAlpha(t.fillHover, rowT), t.radiusSm);
  const float cy = p.y + kRowH * 0.5f;
  const ImU32 color = paletteColor(std::string(colorKey));
  const ImRect check(ImVec2(p.x, std::round(cy - 7.5f)), ImVec2(p.x + 15.0f, std::round(cy - 7.5f) + 15.0f));
  ImGui::PushID(id);
  const Hit ch = hitRect("##check", check);
  ImGui::PopID();
  if (on) {
    dl->AddRectFilled(check.Min, check.Max, color, 4.5f);
    drawInnerHighlight(dl, check.Min, check.Max, 4.5f, t.glassHighlight);
    drawIcon(dl, IconId::Check, ImVec2(check.Min.x + 2.0f, check.Min.y + 2.0f), 11.0f, IM_COL32_WHITE);  // on the colour
  } else {
    dl->AddRectFilled(check.Min, check.Max, t.inputBg, 4.5f);
    dl->AddRect(ImVec2(check.Min.x + 0.75f, check.Min.y + 0.75f), ImVec2(check.Max.x - 0.75f, check.Max.y - 0.75f), color, 4.0f, 1.5f);
  }
  if (ch.hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tooltip(on ? hideTip : showTip);
  }
  if (ch.pressed && onToggle) onToggle(!on);
  float x = check.Max.x + 8.0f;
  drawIcon(dl, icon, ImVec2(x, std::round(cy - 6.0f)), 12.0f, t.textSecondary);
  x += 12.0f + 6.0f;
  drawText(dl, ImVec2(x, p.y + 3.0f), label, TextStyle{12.5f, 550, t.textSecondary, 1.5f});
  ImGui::Dummy(ImVec2(width, kRowH));
}

}  // namespace

void calendarSidebar(const ImRect& box, const std::vector<CalendarCollection>& calendars, bool showAlarms,
                     bool showTasks, const SidebarActions& a) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawPanel(dl, box);
  const ImRect inner(ImVec2(box.Min.x + 1, box.Min.y + 1), ImVec2(box.Max.x - 1, box.Max.y - 1));
  ImGui::SetCursorScreenPos(inner.Min);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 14.0f));
  ImGui::BeginChild("##calendar-sidebar", inner.GetSize(), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar();

  std::vector<const CalendarCollection*> local, google;
  for (const CalendarCollection& c : calendars) (c.source == CalendarSource::Local ? local : google).push_back(&c);

  // ---- My calendars ----
  sectionTitle("My calendars");
  for (size_t i = 0; i < local.size(); ++i) {
    if (i > 0) gap(1);
    // The bootstrap calendar stays: it's the guaranteed home for a new event
    // when nothing else exists.
    calendarRow(*local[i], local[i]->id != core::kLocalCalendarId, a);
  }
  gap(7);
  const float width = ImGui::GetContentRegionAvail().x;
  if (g_adding) {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    const ImVec2 p = w->DC.CursorPos;
    // Form background is drawn after measuring, in a channel below the content.
    ImDrawListSplitter split;
    split.Split(w->DrawList, 2);
    split.SetCurrentChannel(w->DrawList, 1);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 10.0f, p.y + 10.0f));
    ImGui::BeginGroup();
    const float innerW = width - 20.0f;
    if (g_focusInput) {
      ImGui::SetKeyboardFocusHere();
      g_focusInput = false;
    }
    TextInputOptions io;
    io.placeholder = "Calendar name";
    io.width = innerW;
    io.fontWeight = 400;
    io.flags = ImGuiInputTextFlags_EnterReturnsTrue;
    const bool enter = textInput("##new-calendar", &g_newName, io);
    bool submit = enter;
    bool cancel = ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    gap(7);
    float sh = 0;
    const ImVec2 sp = ImGui::GetCursorScreenPos();
    const std::string picked = swatches("##new-colors", sp, innerW, g_newColor, &sh);
    if (!picked.empty()) g_newColor = picked;
    ImGui::Dummy(ImVec2(innerW, sh));
    gap(7);
    const ImVec2 cancelSz = buttonSize("Cancel", ButtonOptions{ButtonVariant::Ghost});
    const ImVec2 addSz = buttonSize("Add", ButtonOptions{ButtonVariant::Primary});
    ImGui::SetCursorScreenPos(ImVec2(p.x + 10.0f + innerW - cancelSz.x - 6.0f - addSz.x, ImGui::GetCursorScreenPos().y));
    if (button("Cancel##new-calendar", ButtonOptions{ButtonVariant::Ghost})) cancel = true;
    ImGui::SameLine(0, 6);
    if (button("Add##new-calendar", ButtonOptions{ButtonVariant::Primary})) submit = true;
    ImGui::EndGroup();
    const float bottom = ImGui::GetItemRectMax().y + 9.0f;
    split.SetCurrentChannel(w->DrawList, 0);
    w->DrawList->AddRectFilled(p, ImVec2(p.x + width, bottom), t.fillSubtle, t.radiusMd);
    w->DrawList->AddRect(p, ImVec2(p.x + width, bottom), t.hairline, t.radiusMd, 1.0f);
    split.Merge(w->DrawList);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(width, bottom - p.y));
    if (submit) {
      bool blank = true;
      for (char c : g_newName) blank = blank && (c == ' ' || c == '\t' || c == '\n');
      if (!blank) {
        if (a.onCreateCalendar) a.onCreateCalendar(g_newName, g_newColor);
        g_newName.clear();
        g_newColor = core::kDefaultCalendarColor;
        g_adding = false;
      }
      requestRedraw();
    }
    if (cancel) {
      g_adding = false;
      requestRedraw();
    }
  } else {
    BoxStyle s;
    s.padding = ImVec2(4, 5);
    s.fontSize = 12.0f;
    s.weight = 600;
    s.text = t.textSecondary;
    s.textHover = t.textPrimary;
    s.bgHover = t.fillHover;
    s.radius = t.radiusSm;
    s.icon = IconId::Plus;
    s.iconSize = 13.0f;
    s.centered = false;
    s.width = width + 8.0f;
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x - 4.0f, ImGui::GetCursorScreenPos().y));
    if (boxButton("##add-calendar", "Add calendar", s)) {
      g_adding = true;
      g_focusInput = true;
      requestRedraw();
    }
  }

  // ---- Google ----
  if (!google.empty()) {
    gap(18);
    sectionTitle("Google");
    for (size_t i = 0; i < google.size(); ++i) {
      if (i > 0) gap(1);
      // Google owns these — unsubscribe in Google, or disconnect the account
      // from the header button.
      calendarRow(*google[i], false, a);
    }
  }

  // ---- Other ----
  gap(18);
  sectionTitle("Other");
  staticRow("##alarms", "Alarms", IconId::Alarm, "amber", showAlarms, "Hide alarms", "Show alarms", a.onToggleAlarms);
  gap(1);
  staticRow("##tasks", "Task deadlines", IconId::Checklist, "violet", showTasks, "Hide task deadlines",
            "Show task deadlines", a.onToggleTasks);
  gap(7);
  text("Alarms and task deadlines are shown here but edited on their own pages. Deadlines are coloured by priority.",
       TextStyle{11.5f, 400, t.textSecondary, 1.45f, true});

  ImGui::EndChild();
}

}  // namespace shiba::ui::calendar
