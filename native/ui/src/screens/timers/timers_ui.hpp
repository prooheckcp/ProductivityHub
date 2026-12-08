// Time Tracker pieces: TimerCard, TimerFormModal, TimerRunModal.
#pragma once

#include <imgui.h>

#include <string>

#include "shiba/core/models.hpp"

namespace shiba::ui::timers {

// ---- TimerCard (features/timers/TimerCard.tsx + .css)
enum class CardAction { None, Open, Edit };
float timerCardHeight(const Timer& timer, float width);
// Draws the card with its top-left at `pos` (absolute) in the current window.
CardAction timerCard(const Timer& timer, TimeMs now, ImVec2 pos, float width, float height, bool hovered);
// Milliseconds until the card's hh:mm:ss next changes (running timers only).
int msUntilNextSecond(const Timer& timer, TimeMs now);

// ---- TimerFormModal (create / edit)
struct TimerForm {
  bool open = false;
  std::string editingId;  // empty: create
  std::string name;
  std::string description;
  Opt<std::string> imagePath;
  Opt<std::string> initialImagePath;
  bool focusName = false;
  bool confirmingDelete = false;
};
void openCreateForm(TimerForm& form);
void openEditForm(TimerForm& form, const Timer& timer);
// Draws while form.open. Handles submit, cancel (discarding an unsaved upload)
// and the nested delete confirmation.
void timerFormModal(TimerForm& form);

// ---- TimerRunModal
struct TimerRun {
  bool open = false;
  std::string timerId;
  bool editing = false;
  std::string draft[3];  // hh, mm, ss
  bool confirmingReset = false;
};
void openRunModal(TimerRun& run, const std::string& timerId);
void timerRunModal(TimerRun& run, TimeMs now);

}  // namespace shiba::ui::timers
