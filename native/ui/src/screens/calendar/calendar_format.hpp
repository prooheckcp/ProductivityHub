// The display formatters calendarGrid.ts builds on toLocale{Date,Time}String.
// core's calendar_grid.hpp leaves them to the UI: here they follow the UI
// language (the Electron app used the system locale, which is what the
// language setting defaults to). Each one mirrors the Intl output for that
// language's default region (en-US, ja-JP, zh-CN, pt-BR, es-ES).
#pragma once

#include <optional>
#include <string>

#include "shiba/core/logic/calendar_grid.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::ui::calendar {

using shiba::TimeMs;
using core::calgrid::CalendarViewMode;

// toLocaleTimeString({hour: 'numeric', minute: '2-digit'}): "1:30 PM" / "13:30".
std::string formatTime(TimeMs ms);
// On-the-hour times drop ":00" ("3 PM"), others keep minutes.
std::string formatTimeCompact(TimeMs ms);
// The time grid's gutter: toLocaleTimeString({hour: 'numeric'}), "" for midnight.
std::string hourLabel(int hour);
// toLocaleDateString({weekday: 'short'}).
std::string weekdayShort(TimeMs ms);
// The toolbar heading for a view.
std::string formatViewTitle(CalendarViewMode view, TimeMs anchorMs);
// Agenda section headings: "Today · Tuesday, December 8".
std::string formatDayHeading(TimeMs ms, TimeMs now);
// toLocaleDateString() with no options: "12/8/2026".
std::string formatNumericDate(TimeMs ms);
// GoogleCalendarModal.tsx formatLastSynced().
std::string formatLastSynced(std::optional<TimeMs> ms, TimeMs now);

// What Chrome shows inside <input type="date"> / <input type="time"> for the
// language: "12/08/2026" / "09:00 AM".
std::string dateInputDisplay(int year, int month0, int day);
std::string dateInputPlaceholder();
std::string timeInputDisplay(int hour, int minute);

}  // namespace shiba::ui::calendar
