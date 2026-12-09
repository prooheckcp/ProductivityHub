// Port of features/calendar/MonthView.tsx + MonthView.css.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;

// Chips per cell before collapsing into "+N more". Six rows have to fit the
// viewport without scrolling, so the cap is what keeps a busy day from pushing
// the grid taller than the page.
constexpr size_t kMaxChips = 3;

// .month-view__weekday: padding 7px 8px, 11px text.
constexpr float kWeekdayH = 7.0f * 2 + 11.0f * 1.5f;
// .month-view__daynum: padding 1px 5px, 11.5px text.
constexpr float kDayNumH = 2.0f + 11.5f * 1.5f;
// .month-view__more: padding 1px 5px, 10.5px text.
constexpr float kMoreH = 2.0f + 10.5f * 1.5f;

// Which cells the user chose to un-collapse, keyed by day timestamp.
std::map<TimeMs, bool> g_expanded;
// Scroll offset of a cell's item list (overflow-y: auto).
std::map<TimeMs, float> g_scroll;

}  // namespace

void resetMonthViewState() {
  g_expanded.clear();
  g_scroll.clear();
}

void drawPanel(ImDrawList* dl, const ImRect& box) {
  glassPanel(dl, box.Min, box.Max);  // glass card, radiusLg, hairline border + highlight + shadows
}

void monthView(const ImRect& box, TimeMs anchorMs, const std::vector<DayData>& days, const ViewActions& actions) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawPanel(dl, box);
  const ImRect inner(ImVec2(box.Min.x + 1, box.Min.y + 1), ImVec2(box.Max.x - 1, box.Max.y - 1));
  const float colW = inner.GetWidth() / 7.0f;
  const TimeMs now = core::nowMs();

  // Weekday header on the sunken surface.
  dl->AddRectFilled(inner.Min, ImVec2(inner.Max.x, inner.Min.y + kWeekdayH), t.fillSubtle, t.radiusLg - 1,
                    ImDrawFlags_RoundTop);
  TextStyle wl = t.type.label;  // small caps, tracked
  wl.lineHeight = 1.5f;
  for (int i = 0; i < 7; ++i) {
    const std::string label = cg::kWeekdayLabels[static_cast<size_t>(i)];
    const float w = textSize(label, wl).x;
    const float x = inner.Min.x + colW * static_cast<float>(i) + (colW - w) * 0.5f;
    drawText(dl, ImVec2(std::round(x), inner.Min.y + 7.0f), label, wl);
  }
  const float gridTop = inner.Min.y + kWeekdayH + 1.0f;
  dl->AddLine(ImVec2(inner.Min.x, gridTop - 0.5f), ImVec2(inner.Max.x, gridTop - 0.5f), t.hairline);

  const float rowH = (inner.Max.y - gridTop) / static_cast<float>(cg::kMonthGridWeeks);
  const int anchorMonth = core::toLocal(anchorMs).month;
  const ImGuiIO& io = ImGui::GetIO();

  ImGui::PushID("##month");
  for (size_t index = 0; index < days.size() && index < 42; ++index) {
    const DayData& day = days[index];
    const int col = static_cast<int>(index % 7);
    const int row = static_cast<int>(index / 7);
    const ImRect cell(ImVec2(std::round(inner.Min.x + colW * static_cast<float>(col)), std::round(gridTop + rowH * static_cast<float>(row))),
                      ImVec2(std::round(inner.Min.x + colW * static_cast<float>(col + 1)),
                             std::round(gridTop + rowH * static_cast<float>(row + 1))));
    const core::LocalTime date = core::toLocal(day.dayStartMs);
    const bool outside = date.month != anchorMonth;
    const bool today = cg::isToday(day.dayStartMs, now);
    ImGui::PushID(static_cast<int>(index));

    // Read by the drag's hit test to resolve the drop target.
    if (actions.drag) actions.drag->addZone(cell, cell, day.dayStartMs);
    const Hit cellHit = hitRect("##cell", cell, true);
    if (cellHit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    // Corner cells follow the panel's rounding.
    ImDrawFlags corner = ImDrawFlags_RoundNone;
    if (row == 5 && col == 0) corner = ImDrawFlags_RoundBottomLeft;
    if (row == 5 && col == 6) corner = ImDrawFlags_RoundBottomRight;
    const float rounding = corner == ImDrawFlags_RoundNone ? 0.0f : t.radiusLg - 1;
    // Leading/trailing days of adjacent months are dimmed, so the month being
    // viewed still reads as a distinct block.
    if (outside) dl->AddRectFilled(cell.Min, cell.Max, t.fillSubtle, rounding, corner);
    const float hovT = tween(ImGui::GetID("##cell-hover"), cellHit.hovered ? 1.0f : 0.0f, 120, Ease::Ease);
    if (hovT > 0.01f) dl->AddRectFilled(cell.Min, cell.Max, withAlpha(t.fillHover, hovT), rounding, corner);
    if (col < 6) dl->AddLine(ImVec2(cell.Max.x - 0.5f, cell.Min.y), ImVec2(cell.Max.x - 0.5f, cell.Max.y), t.hairline);
    if (row < 5) dl->AddLine(ImVec2(cell.Min.x, cell.Max.y - 0.5f), ImVec2(cell.Max.x, cell.Max.y - 0.5f), t.hairline);

    // Day number pill: opens the day.
    const std::string num = std::to_string(date.day);
    const float numW = std::max(22.0f, textWidth(num, 11.5f, 600) + 10.0f);
    const ImRect numR(ImVec2(cell.Min.x + 5.0f, cell.Min.y + 4.0f), ImVec2(cell.Min.x + 5.0f + numW, cell.Min.y + 4.0f + kDayNumH));
    const Hit numHit = hitRect("##daynum", numR);
    ImU32 numCol = outside ? t.textTertiary : t.textSecondary;
    if (today) {
      fillAccentSheen(dl, numR.Min, numR.Max, kDayNumH * 0.5f);
      numCol = t.accentContrast;
    } else if (numHit.hovered) {
      dl->AddRectFilled(numR.Min, numR.Max, t.fillPressed, kDayNumH * 0.5f);
      numCol = t.textPrimary;
    }
    if (numHit.hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      tooltip("Open this day");
    }
    TextStyle ns{11.5f, 600, numCol, 1.5f};
    ns.tabular = true;
    drawText(dl, ImVec2(numR.Min.x + 5.0f, numR.Min.y + 1.0f), num, ns);
    bool consumed = false;
    if (numHit.pressed && actions.onOpenDay) {
      actions.onOpenDay(day.dayStartMs);
      consumed = true;
    }

    // Items, clipped to the cell (overflow-y: auto).
    const ImRect area(ImVec2(cell.Min.x + 5.0f, numR.Max.y + 2.0f), ImVec2(cell.Max.x - 5.0f, cell.Max.y - 5.0f));
    const bool isExpanded = g_expanded.count(day.dayStartMs) > 0;
    // Collapsed cells show at most kMaxChips, and never more than fit above the
    // "+N more" link: in short cells the link would otherwise sit below the clip.
    size_t cap = kMaxChips;
    if (!isExpanded) {
      const float slot = kChipHeight + 1.0f;
      const size_t fitAll = static_cast<size_t>(std::max(0.0f, std::floor((area.GetHeight() + 1.0f) / slot)));
      if (day.items.size() > std::min(cap, fitAll))
        cap = std::min(cap, static_cast<size_t>(std::max(0.0f, std::floor((area.GetHeight() - kMoreH + 1.0f) / slot))));
    }
    const size_t visible = isExpanded ? day.items.size() : std::min(day.items.size(), cap);
    const size_t hidden = day.items.size() - visible;
    float contentH = static_cast<float>(visible) * (kChipHeight + 1.0f) + (hidden > 0 ? kMoreH : 0.0f);
    if (contentH > 0 && hidden == 0) contentH -= 1.0f;
    float& scroll = g_scroll[day.dayStartMs];
    const float maxScroll = std::max(0.0f, contentH - area.GetHeight());
    if (maxScroll > 0 && area.Contains(io.MousePos) && io.MouseWheel != 0 && ImGui::IsWindowHovered()) {
      scroll -= io.MouseWheel * 20.0f;
      requestRedraw();
    }
    scroll = std::clamp(scroll, 0.0f, maxScroll);
    if (area.GetHeight() > 0) {
      ImGui::PushClipRect(area.Min, area.Max, true);
      float y = area.Min.y - scroll;
      for (size_t i = 0; i < visible; ++i) {
        const CalendarItem& item = day.items[i];
        const ImRect r(ImVec2(area.Min.x, y), ImVec2(area.Max.x, y + kChipHeight));
        if (eventChip(item, r, ChipVariant::Chip, actions.drag) && actions.onSelectItem) {
          actions.onSelectItem(item);
          consumed = true;
        }
        y += kChipHeight + 1.0f;
      }
      if (hidden > 0) {
        const std::string label = "+" + std::to_string(hidden) + " more";
        const float w = textWidth(label, 10.5f, 600) + 10.0f;
        const ImRect mr(ImVec2(area.Min.x, y), ImVec2(area.Min.x + w, y + kMoreH));
        const Hit mh = hitRect("##more", mr);
        if (mh.hovered) {
          dl->AddRectFilled(mr.Min, mr.Max, t.fillPressed, t.radiusXs);
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        drawText(dl, ImVec2(mr.Min.x + 5.0f, mr.Min.y + 1.0f), label,
                 TextStyle{10.5f, 600, mh.hovered ? t.textPrimary : t.textTertiary, 1.5f});
        if (mh.pressed) {
          g_expanded[day.dayStartMs] = true;
          consumed = true;
          requestRedraw();
        }
      }
      ImGui::PopClipRect();
    }

    if (cellHit.pressed && !consumed && actions.onCreateAt && !(actions.drag && actions.drag->shouldSuppressClick()))
      actions.onCreateAt(day.dayStartMs, false);
    ImGui::PopID();
  }
  ImGui::PopID();
}

}  // namespace shiba::ui::calendar
