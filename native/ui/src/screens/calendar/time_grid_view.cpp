// Port of features/calendar/TimeGridView.tsx + TimeGridView.css (week/day).
#include <algorithm>
#include <cmath>
#include <string>

#include "calendar_format.hpp"
#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;

// Width of the hour-label gutter, shared by the header, all-day strip and body
// so all three stay in column alignment.
constexpr float kGutter = 58.0f;
constexpr float kHourHeight = 46.0f;
constexpr float kBodyHeight = kHourHeight * 24;
// Where the scroll area lands on mount. Opening on midnight would show an empty
// grid for most people; 7am puts the working day in view immediately.
constexpr int kInitialScrollHour = 7;
// The all-day strip grows with its content up to a point, then scrolls.
constexpr float kAllDayMax = 84.0f;

float g_allDayScroll = 0.0f;
// The 7am scroll is retried until it sticks: on the first frame the child has no
// content size yet, so ImGui clamps the requested scroll to 0.
bool g_pendingScroll = false;

}  // namespace

void timeGridView(const ImRect& box, CalendarViewMode view, const std::vector<DayData>& days,
                  const ViewActions& actions, bool resetScroll) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawPanel(dl, box);
  const ImRect inner(ImVec2(box.Min.x + 1, box.Min.y + 1), ImVec2(box.Max.x - 1, box.Max.y - 1));
  const TimeMs now = core::nowMs();
  const float colsW = inner.GetWidth() - kGutter;
  const float dayW = colsW / static_cast<float>(std::max<size_t>(1, days.size()));
  auto colX = [&](size_t i) { return std::round(inner.Min.x + kGutter + dayW * static_cast<float>(i)); };
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::PushID("##timegrid");

  // ---- Header ----
  bool anyToday = false;
  for (const DayData& d : days) anyToday = anyToday || cg::isToday(d.dayStartMs, now);
  const float headerH = 14.0f + (anyToday ? 24.0f : 15.0f * 1.5f);
  dl->AddRectFilled(inner.Min, ImVec2(inner.Max.x, inner.Min.y + headerH), t.fillSubtle, t.radiusLg - 1,
                    ImDrawFlags_RoundTop);
  const float numBase = baselineOffset(15.0f, 650, 1.5f);
  const float nameBase = baselineOffset(11.0f, 650, 1.5f);
  for (size_t i = 0; i < days.size(); ++i) {
    const TimeMs dayStart = days[i].dayStartMs;
    const bool today = cg::isToday(dayStart, now);
    const float x0 = colX(i);
    const float x1 = i + 1 < days.size() ? colX(i + 1) : inner.Max.x;
    dl->AddLine(ImVec2(x0 + 0.5f, inner.Min.y), ImVec2(x0 + 0.5f, inner.Min.y + headerH), t.hairline);
    const std::string name = upper(weekdayShort(dayStart));
    const std::string num = std::to_string(core::toLocal(dayStart).day);
    const float nameW = spacedTextWidth(name, 11.0f, 650, 0.04f);
    const float numW = today ? 24.0f : textWidth(num, 15.0f, 650);
    const float total = nameW + 6.0f + numW;
    const float sx = std::round(x0 + 1 + (x1 - x0 - 1 - total) * 0.5f);
    // Both pieces sit on one baseline (align-items: baseline).
    const float rowTop = inner.Min.y + 7.0f;
    const float baseline = today ? rowTop + 12.0f + (baselineOffset(12.5f, 650, 1.5f) - 12.5f * 0.75f)
                                 : rowTop + numBase;
    drawSpacedText(dl, ImVec2(sx, baseline - nameBase), name, TextStyle{11.0f, 650, today ? t.accentText : t.textTertiary, 1.5f},
                   0.04f);
    const float nx = sx + nameW + 6.0f;
    if (today) {
      fillAccentSheen(dl, ImVec2(nx, rowTop), ImVec2(nx + 24.0f, rowTop + 24.0f), 12.0f);
      const float w = textWidth(num, 12.5f, 650);
      drawText(dl, ImVec2(std::round(nx + (24.0f - w) * 0.5f), rowTop + 12.0f - 12.5f * 0.75f), num,
               TextStyle{12.5f, 650, t.accentContrast, 1.5f});
    } else {
      TextStyle ns{15.0f, 650, t.textPrimary, 1.5f};
      ns.letterSpacing = -0.2f;
      drawText(dl, ImVec2(nx, baseline - numBase), num, ns);
    }
  }
  float y = inner.Min.y + headerH;
  dl->AddLine(ImVec2(inner.Min.x, y + 0.5f), ImVec2(inner.Max.x, y + 0.5f), t.hairline);
  y += 1.0f;

  // ---- All-day strip ----
  bool hasAllDay = false;
  size_t maxAllDay = 0;
  for (const DayData& d : days) {
    hasAllDay = hasAllDay || !d.allDay.empty();
    maxAllDay = std::max(maxAllDay, d.allDay.size());
  }
  if (hasAllDay) {
    const float content = 8.0f + static_cast<float>(maxAllDay) * kChipHeight + static_cast<float>(maxAllDay - 1) * 2.0f;
    const float labelH = 10.0f + 10.0f * 1.5f;
    const float stripH = std::min(kAllDayMax, std::max(content, labelH));
    const ImRect strip(ImVec2(inner.Min.x, y), ImVec2(inner.Max.x, y + stripH));
    const float maxScroll = std::max(0.0f, content - stripH);
    if (maxScroll > 0 && strip.Contains(io.MousePos) && io.MouseWheel != 0 && ImGui::IsWindowHovered()) {
      g_allDayScroll -= io.MouseWheel * 20.0f;
      requestRedraw();
    }
    g_allDayScroll = std::clamp(g_allDayScroll, 0.0f, maxScroll);
    ImGui::PushClipRect(strip.Min, strip.Max, true);
    const float top = y - g_allDayScroll;
    const std::string label = "ALL DAY";
    const float lw = spacedTextWidth(label, 10.0f, 600, 0.04f);
    drawSpacedText(dl, ImVec2(inner.Min.x + kGutter - 6.0f - lw, top + 5.0f), label, TextStyle{10.0f, 600, t.textTertiary, 1.5f},
                   0.04f);
    for (size_t i = 0; i < days.size(); ++i) {
      const DayData& d = days[i];
      const float x0 = colX(i);
      const float x1 = i + 1 < days.size() ? colX(i + 1) : inner.Max.x;
      const ImRect cell(ImVec2(x0, top), ImVec2(x1, std::max(top + content, y + stripH)));
      ImGui::PushID(static_cast<int>(i));
      if (actions.drag) actions.drag->addZone(cell, ImRect(ImMax(cell.Min, strip.Min), ImMin(cell.Max, strip.Max)), d.dayStartMs);
      const Hit h = hitRect("##allday", cell, true);
      if (h.hovered) {
        dl->AddRectFilled(ImVec2(x0 + 1, cell.Min.y), cell.Max, t.fillHover);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      }
      dl->AddLine(ImVec2(x0 + 0.5f, cell.Min.y), ImVec2(x0 + 0.5f, cell.Max.y), t.hairline);
      bool consumed = false;
      float cy = top + 4.0f;
      for (const CalendarItem& item : d.allDay) {
        const ImRect r(ImVec2(x0 + 1 + 4.0f, cy), ImVec2(x1 - 4.0f, cy + kChipHeight));
        if (eventChip(item, r, ChipVariant::Chip, actions.drag) && actions.onSelectItem) {
          actions.onSelectItem(item);
          consumed = true;
        }
        cy += kChipHeight + 2.0f;
      }
      if (h.pressed && !consumed && actions.onCreateAt && !(actions.drag && actions.drag->shouldSuppressClick()))
        actions.onCreateAt(d.dayStartMs, true);
      ImGui::PopID();
    }
    ImGui::PopClipRect();
    y += stripH;
    dl->AddLine(ImVec2(inner.Min.x, y + 0.5f), ImVec2(inner.Max.x, y + 0.5f), t.hairline);
    y += 1.0f;
  }

  // ---- Scrolling hour grid ----
  const ImVec2 scrollSize(inner.GetWidth(), std::max(1.0f, inner.Max.y - y));
  ImGui::SetCursorScreenPos(ImVec2(inner.Min.x, y));
  // Opens at 7 AM, or further down when "now" would sit in the lower part of
  // the view, so the current time (and anything just created at it) is in view.
  float initialScroll = kBodyHeight * kInitialScrollHour / 24.0f;
  if (anyToday) {
    const float nowY = kBodyHeight * static_cast<float>(now - cg::startOfDay(now)) / static_cast<float>(cg::kDayMs);
    initialScroll = std::max(initialScroll, nowY - scrollSize.y * 0.4f);
  }
  if (resetScroll) g_pendingScroll = true;
  if (g_pendingScroll) ImGui::SetNextWindowScroll(ImVec2(0.0f, initialScroll));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::BeginChild("##scroll", scrollSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar();
  {
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float cw = (width - kGutter) / static_cast<float>(std::max<size_t>(1, days.size()));
    auto bx = [&](size_t i) { return std::round(origin.x + kGutter + cw * static_cast<float>(i)); };
    const ImRect visible(ImGui::GetWindowPos(), ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowSize().x,
                                                      ImGui::GetWindowPos().y + ImGui::GetWindowSize().y));
    // Gutter hour labels.
    for (int hour = 1; hour < 24; ++hour) {
      const std::string label = hourLabel(hour);
      const float w = textWidth(label, 10.5f, 550);
      drawText(cdl, ImVec2(origin.x + kGutter - 8.0f - w, origin.y + kHourHeight * static_cast<float>(hour) - 7.0f), label,
               TextStyle{10.5f, 550, t.textTertiary, 1.5f});
    }
    for (size_t i = 0; i < days.size(); ++i) {
      const DayData& d = days[i];
      const float x0 = bx(i);
      const float x1 = i + 1 < days.size() ? bx(i + 1) : origin.x + width;
      const ImRect col(ImVec2(x0, origin.y), ImVec2(x1, origin.y + kBodyHeight));
      ImGui::PushID(static_cast<int>(i) + 100);
      // The hour area is the drop zone: the drag reads it plus its rect to turn
      // a pointer position into a time of day.
      if (actions.drag) actions.drag->addZone(col, ImRect(ImMax(col.Min, visible.Min), ImMin(col.Max, visible.Max)), d.dayStartMs);
      const Hit h = hitRect("##column", col, true);
      if (h.hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const int hour = std::clamp(static_cast<int>((io.MousePos.y - origin.y) / kHourHeight), 0, 23);
        cdl->AddRectFilled(ImVec2(x0 + 1, origin.y + kHourHeight * static_cast<float>(hour)),
                           ImVec2(x1, origin.y + kHourHeight * static_cast<float>(hour + 1) - 1.0f), t.fillHover);
      }
      cdl->AddLine(ImVec2(x0 + 0.5f, col.Min.y), ImVec2(x0 + 0.5f, col.Max.y), t.hairline);
      for (int hour = 0; hour < 24; ++hour) {
        const float ly = origin.y + kHourHeight * static_cast<float>(hour + 1) - 0.5f;
        cdl->AddLine(ImVec2(x0 + 1, ly), ImVec2(x1, ly), t.hairline);
      }

      bool consumed = false;
      const float padL = x0 + 1.0f;
      const float padW = x1 - padL;
      for (const PositionedItem& p : d.layout) {
        // Overlapping events split the column between them, with a small inset
        // so their edges stay distinguishable.
        const float left = padL + padW * static_cast<float>(p.column) / static_cast<float>(p.columns) + 2.0f;
        const float w = padW / static_cast<float>(p.columns) - 4.0f;
        const float top = origin.y + static_cast<float>(p.topPct / 100.0) * kBodyHeight;
        const float hgt = static_cast<float>(p.heightPct / 100.0) * kBodyHeight;
        const ImRect r(ImVec2(std::round(left), std::round(top)), ImVec2(std::round(left + w), std::round(top + hgt)));
        if (eventChip(p.item, r, ChipVariant::Block, actions.drag) && actions.onSelectItem) {
          actions.onSelectItem(p.item);
          consumed = true;
        }
      }

      if (cg::isToday(d.dayStartMs, now)) {
        const double pct = static_cast<double>(now - cg::startOfDay(now)) / static_cast<double>(cg::kDayMs);
        const float ny = std::round(origin.y + static_cast<float>(pct) * kBodyHeight);
        cdl->AddRectFilled(ImVec2(x0 + 1, ny), ImVec2(x1, ny + 2.0f), t.danger);
        cdl->AddCircleFilled(ImVec2(x0 + 1, ny - 1.0f), 4.0f, t.danger, 16);
        // The line moves with the clock; a frame a minute keeps it honest.
        requestRedrawIn(60'000);
      }

      if (h.pressed && !consumed && actions.onCreateAt && !(actions.drag && actions.drag->shouldSuppressClick())) {
        const double ratio = std::clamp(static_cast<double>((io.MousePos.y - col.Min.y) / col.GetHeight()), 0.0, 1.0);
        actions.onCreateAt(cg::snapToSlot(d.dayStartMs + static_cast<TimeMs>(ratio * static_cast<double>(cg::kDayMs))), false);
      }
      ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(width, kBodyHeight));
    if (g_pendingScroll) {
      const float target = std::min(initialScroll, std::max(0.0f, kBodyHeight - ImGui::GetWindowHeight()));
      if (std::fabs(ImGui::GetScrollY() - target) < 1.0f)
        g_pendingScroll = false;
      else
        requestRedraw();
    }
  }
  ImGui::EndChild();
  ImGui::PopID();
  (void)view;
}

}  // namespace shiba::ui::calendar
