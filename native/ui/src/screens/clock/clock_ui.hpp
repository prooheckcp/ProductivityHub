// Alarms & Timers pieces: AlarmRow, AlarmFormModal, CountdownTimerCard,
// CountdownTimerFormModal (features/clock/*).
#pragma once

#include <imgui.h>

#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::clock {

// ---- AlarmRow
enum class AlarmRowAction { None, Edit, Delete, Toggle };
float alarmRowHeight();
// `contentMin`/`contentW`: the row's content box (inside its 6px side padding).
AlarmRowAction alarmRow(const Alarm& alarm, TimeMs now, ImVec2 rowMin, float rowW, bool last);

// ---- AlarmFormModal
struct AlarmForm {
  bool open = false;
  std::string editingId;
  std::string name;
  int hour = 8;
  int minute = 0;
  AlarmRepeat repeat = AlarmRepeat::Once;
  std::vector<int> daysOfWeek;
  bool enabled = true;
  bool focusName = false;
  int timeSegment = -1;  // focused segment of the time field (0 h, 1 m, 2 AM/PM)
  std::string timeTyped;
};
void openCreateAlarm(AlarmForm& form);
void openEditAlarm(AlarmForm& form, const Alarm& alarm);
// Returns true when Delete was pressed (the page closes the form and confirms).
bool alarmFormModal(AlarmForm& form);

// ---- CountdownTimerCard
enum class CountdownAction { None, Play, Pause, Restart, Delete };
float countdownCardHeight();
// highlight: 0..1 progress of the 1.8 s deep-link flash, or < 0.
CountdownAction countdownCard(const CountdownTimer& timer, TimeMs now, ImVec2 pos, float width, float highlight);
int msUntilCountdownTick(const CountdownTimer& timer, TimeMs now);

// ---- CountdownTimerFormModal
struct CountdownForm {
  bool open = false;
  std::string name;
  std::string hours = "0", minutes = "5", seconds = "0";
  bool focusName = false;
};
void openCreateCountdown(CountdownForm& form);
void countdownFormModal(CountdownForm& form);

}  // namespace shiba::ui::clock
