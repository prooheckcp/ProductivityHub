// Stand-ins for the native form controls the event form uses: <select>,
// <input type="date">, <input type="time"> and <input type="number">, styled
// like the .event-form__* rules (8px 10px padding, 1px border, radius-sm,
// 12.5px text from the enclosing .form-field).
#pragma once

#include <string>
#include <vector>

namespace shiba::ui::calendar {

// The control height for the 12.5px form font: 1.5 line box + 8px padding + border.
inline constexpr float kFieldHeight = 12.5f * 1.5f + 16.0f + 2.0f;

// <select>. Returns true when *current changed.
bool formSelect(const char* id, int* current, const std::vector<std::string>& items, float width, bool disabled = false);

// <input type="date">: a box showing the date the way Chrome does for the UI
// language, opening a month picker on click. *ymd is "YYYY-MM-DD" ("" = empty).
bool dateField(const char* id, std::string* ymd, float width);

// <input type="time">: typed as "9:30", "09:30", "9:30 pm"... *hm is "HH:MM".
bool timeField(const char* id, std::string* hm, float width);

// <input type="number">: *value follows Number(text) (0 for empty text).
bool numberField(const char* id, int* value, float width);

}  // namespace shiba::ui::calendar
