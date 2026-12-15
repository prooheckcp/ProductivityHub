// The calendar's views (features/calendar/*View.tsx, EventChip.tsx,
// CalendarSidebar.tsx). Each draws into an absolute rectangle the page hands
// it (the CSS flex layout of Calendar.css is resolved by the page).
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <string>
#include <vector>

#include "event_drag.hpp"
#include "shiba/core/logic/calendar_grid.hpp"
#include "shiba/core/models.hpp"
#include "shiba/core/stores/calendar.hpp"

namespace shiba::ui::calendar {

using core::calgrid::CalendarViewMode;
using core::calgrid::PositionedItem;

// One day's bucketed items, computed once per change by the page.
struct DayData {
  TimeMs dayStartMs = 0;
  std::vector<CalendarItem> items;       // itemsOnDay
  std::vector<PositionedItem> layout;    // layoutDayItems (time grid only)
  std::vector<CalendarItem> allDay;      // allDayItems (time grid only)
};

struct ViewActions {
  std::function<void(const CalendarItem&)> onSelectItem;
  std::function<void(TimeMs startMs, bool allDay)> onCreateAt;
  std::function<void(TimeMs dayStartMs)> onOpenDay;
  EventDrag* drag = nullptr;
};

// ---- EventChip ----
enum class ChipVariant { Chip, Block };
// .event-chip: padding 2px 5px, 11.5px text with a 1.5 line box.
inline constexpr float kChipHeight = 2 * 2.0f + 11.5f * 1.5f;
// Draws one item; returns true when clicked. `drag` null = not draggable.
bool eventChip(const CalendarItem& item, const ImRect& r, ChipVariant variant, EventDrag* drag);

// ---- Views ----
void monthView(const ImRect& box, TimeMs anchorMs, const std::vector<DayData>& days, const ViewActions& actions);
// `resetScroll`: on mount / view switch, scroll to 7am.
void timeGridView(const ImRect& box, CalendarViewMode view, const std::vector<DayData>& days,
                  const ViewActions& actions, bool resetScroll);
void agendaView(const ImRect& box, const std::vector<DayData>& days, const ViewActions& actions);
// Drops per-view UI state (month "+N more" expansions) on a view switch.
void resetMonthViewState();

// ---- CalendarSidebar ----
struct SidebarActions {
  std::function<void(bool)> onToggleAlarms;
  std::function<void(bool)> onToggleTasks;
  std::function<void(const CalendarCollection&, bool)> onToggleVisible;
  std::function<void(const CalendarCollection&, const std::string&)> onChangeColor;
  std::function<void(const std::string&, const std::string&)> onCreateCalendar;
  std::function<void(const CalendarCollection&)> onDeleteCalendar;
};
void calendarSidebar(const ImRect& box, const std::vector<CalendarCollection>& calendars, bool showAlarms,
                     bool showTasks, const SidebarActions& actions);

// Frame shared by every view panel: surface, 1px border, radius-md, shadow-sm.
void drawPanel(ImDrawList* dl, const ImRect& box);

}  // namespace shiba::ui::calendar
