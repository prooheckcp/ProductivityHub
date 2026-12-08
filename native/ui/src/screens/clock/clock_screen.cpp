// pages/Clock.tsx + Clock.css ("/clock", "/clock/alarms", "/clock/timers").
//
// Screenshot states (SHIBA_DEBUG_STATE): clock.alarm-form, clock.alarm-edit
// (first alarm), clock.alarm-delete, clock.timer-form, clock.timer-delete,
// clock.highlight (flash the first countdown timer, frozen mid-flash).
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <string>

#include <nlohmann/json.hpp>

#include "screens/clock/alarm_math.hpp"
#include "screens/clock/clock_state.hpp"
#include "screens/clock/clock_ui.hpp"
#include "screens/timers/controls.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::clock {
namespace {

constexpr double kFlashMs = 1800.0;

struct Screen {
  AlarmForm alarmForm;
  CountdownForm countdownForm;
  bool confirmAlarmDelete = false;
  std::string deletingAlarmId;
  bool confirmTimerDelete = false;
  std::string deletingTimerId;
  std::string highlightId;
  double highlightStart = 0;
  bool highlightScroll = false;
  bool frozenHighlight = false;
  nlohmann::json lastState;
  std::string lastView;
  int lastFrame = -10;
  bool debugApplied = false;
};

Screen& screen() {
  static Screen s;
  return s;
}

void applyDebugState(Screen& s, const ClockState& st) {
  if (s.debugApplied || st.loading) return;
  s.debugApplied = true;
  const char* env = std::getenv("SHIBA_DEBUG_STATE");
  if (!env) return;
  const std::string v = env;
  if (v == "clock.alarm-form") openCreateAlarm(s.alarmForm);
  if (v == "clock.timer-form") openCreateCountdown(s.countdownForm);
  if (!st.alarms.empty() && v == "clock.alarm-edit") openEditAlarm(s.alarmForm, st.alarms.front());
  if (!st.alarms.empty() && v == "clock.alarm-delete") {
    s.deletingAlarmId = st.alarms.front().id;
    s.confirmAlarmDelete = true;
  }
  if (!st.countdownTimers.empty() && v == "clock.timer-delete") {
    s.deletingTimerId = st.countdownTimers.front().id;
    s.confirmTimerDelete = true;
  }
  if (!st.countdownTimers.empty() && v == "clock.highlight") {
    s.highlightId = st.countdownTimers.front().id;
    s.frozenHighlight = true;
  }
}

void drawClock(const Route& route) {
  Screen& s = screen();
  const ClockState& st = useClock();
  const TimeMs now = core::nowMs();
  auto vp = route.params.find("view");
  const std::string view = (vp != route.params.end() && vp->second == "timers") ? "timers" : "alarms";

  // Deep link from the overlay (location.state.openTimerId on /clock/timers):
  // scroll to the countdown timer and flash it.
  const int frame = ImGui::GetFrameCount();
  if (frame - s.lastFrame > 1) s.lastState = nullptr;
  s.lastFrame = frame;
  if (route.state != s.lastState || view != s.lastView) {
    s.lastState = route.state;
    s.lastView = view;
    if (view == "timers" && route.state.is_object() && route.state.contains("openTimerId") &&
        route.state["openTimerId"].is_string()) {
      s.highlightId = route.state["openTimerId"].get<std::string>();
      s.highlightStart = ImGui::GetTime();
      s.highlightScroll = true;
    }
  }
  applyDebugState(s, st);

  pageHeader("Alarms & Timers", "Set alarms and countdown timers, just like your phone's clock app.", [&] {
    if (button(view == "alarms" ? "New Alarm##clock-header" : "New Timer##clock-header",
               ButtonOptions{ButtonVariant::Primary, IconId::Plus})) {
      if (view == "alarms")
        openCreateAlarm(s.alarmForm);
      else
        openCreateCountdown(s.countdownForm);
    }
  });

  int64_t nextRedraw = -1;
  auto wantRedraw = [&](int64_t ms) {
    if (ms >= 0 && (nextRedraw < 0 || ms < nextRedraw)) nextRedraw = ms;
  };

  if (view == "alarms") {
    if (!st.loading && st.alarms.empty()) {
      emptyState("No alarms yet", "Create an alarm to get pinged at a specific time.", [&] {
        if (button("New Alarm##clock-empty", ButtonOptions{ButtonVariant::Secondary, IconId::Plus})) openCreateAlarm(s.alarmForm);
      });
    } else {
      std::vector<Alarm> sorted = st.alarms;
      std::stable_sort(sorted.begin(), sorted.end(),
                       [](const Alarm& a, const Alarm& b) { return a.hour * 60 + a.minute < b.hour * 60 + b.minute; });
      // .clock-page__list: padding 4px 18px, radius-md, surface, border.
      const Tokens& t = tokens();
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const float avail = ImGui::GetContentRegionAvail().x;
      const ImVec2 origin = ImGui::GetCursorScreenPos();
      const float rowH = alarmRowHeight();
      const float listH = 2.0f + 8.0f + rowH * static_cast<float>(sorted.size()) - 1.0f;  // last row has no border
      dl->AddRectFilled(origin, ImVec2(origin.x + avail, origin.y + listH), t.surface, t.radiusMd);
      dl->AddRect(origin, ImVec2(origin.x + avail, origin.y + listH), t.border, t.radiusMd, 1.0f);
      float y = origin.y + 1.0f + 4.0f;
      for (size_t i = 0; i < sorted.size(); ++i) {
        const Alarm& a = sorted[i];
        // margin: 0 -6px inside the 18px side padding.
        const AlarmRowAction act = alarmRow(a, now, ImVec2(origin.x + 1 + 18 - 6, y), avail - 2 - 36 + 12, i + 1 == sorted.size());
        if (act == AlarmRowAction::Edit) openEditAlarm(s.alarmForm, a);
        if (act == AlarmRowAction::Delete) {
          s.deletingAlarmId = a.id;
          s.confirmAlarmDelete = true;
        }
        if (act == AlarmRowAction::Toggle) setAlarmEnabled(a, !a.enabled);
        y += rowH;
      }
      ImGui::SetCursorScreenPos(origin);
      ImGui::Dummy(ImVec2(avail, listH));
      // "in 12m" moves with the clock: wake when the rounded minute flips.
      wantRedraw(msUntilAlarmTextChanges(st.alarms, now));
    }
  } else {
    if (!st.loading && st.countdownTimers.empty()) {
      emptyState("No timers yet", "Create a countdown timer — it'll notify you (and make some noise) when it hits zero.", [&] {
        if (button("New Timer##clock-empty", ButtonOptions{ButtonVariant::Secondary, IconId::Plus}))
          openCreateCountdown(s.countdownForm);
      });
    } else {
      // .clock-page__timer-grid: repeat(auto-fill, minmax(220px, 1fr)), gap 16px.
      constexpr float kGap = 16.0f;
      const float avail = ImGui::GetContentRegionAvail().x;
      const int cols = timers::gridColumns(avail, 220.0f, kGap);
      const float colW = std::floor((avail - kGap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
      const float cardH = countdownCardHeight();
      const ImVec2 origin = ImGui::GetCursorScreenPos();
      const ImRect clip = ImGui::GetCurrentWindow()->ClipRect;
      float highlight = -1.0f;
      if (!s.highlightId.empty()) {
        const double elapsed = (ImGui::GetTime() - s.highlightStart) * 1000.0;
        if (s.frozenHighlight) {
          highlight = 0.5f;
        } else if (elapsed >= kFlashMs) {
          s.highlightId.clear();
        } else {
          highlight = static_cast<float>(elapsed / kFlashMs);
          requestRedrawIn(16);
        }
      }
      const std::vector<CountdownTimer> list = st.countdownTimers;
      for (size_t i = 0; i < list.size(); ++i) {
        const CountdownTimer& c = list[i];
        const size_t row = i / static_cast<size_t>(cols), col = i % static_cast<size_t>(cols);
        const ImVec2 pos(origin.x + static_cast<float>(col) * (colW + kGap), origin.y + static_cast<float>(row) * (cardH + kGap));
        const bool lit = c.id == s.highlightId;
        if (lit && s.highlightScroll) {
          // scrollIntoView({ block: 'center' })
          ImGui::SetCursorScreenPos(pos);
          ImGui::Dummy(ImVec2(colW, cardH));
          ImGui::SetScrollHereY(0.5f);
          s.highlightScroll = false;
        }
        const CountdownAction act = countdownCard(c, now, pos, colW, lit ? highlight : -1.0f);
        switch (act) {
          case CountdownAction::Play: startCountdownTimer(c.id); break;
          case CountdownAction::Pause: pauseCountdownTimer(c.id); break;
          case CountdownAction::Restart: restartCountdownTimer(c.id); break;
          case CountdownAction::Delete:
            s.deletingTimerId = c.id;
            s.confirmTimerDelete = true;
            break;
          case CountdownAction::None: break;
        }
        if (ImRect(pos, ImVec2(pos.x + colW, pos.y + cardH)).Overlaps(clip)) wantRedraw(msUntilCountdownTick(c, now));
      }
      const size_t rows = (list.size() + static_cast<size_t>(cols) - 1) / static_cast<size_t>(cols);
      ImGui::SetCursorScreenPos(origin);
      ImGui::Dummy(ImVec2(avail, static_cast<float>(rows) * cardH + kGap * static_cast<float>(rows > 0 ? rows - 1 : 0)));
    }
  }
  if (nextRedraw >= 0) requestRedrawIn(static_cast<int>(std::clamp<int64_t>(nextRedraw, 16, 60000)));

  if (alarmFormModal(s.alarmForm)) {
    // onDelete: close the edit form, then confirm.
    s.deletingAlarmId = s.alarmForm.editingId;
    s.confirmAlarmDelete = true;
  }
  countdownFormModal(s.countdownForm);

  if (confirmDialog("Delete this alarm?", "This can't be undone.", &s.confirmAlarmDelete, "Delete") == ConfirmResult::Confirmed)
    removeAlarm(s.deletingAlarmId);
  if (confirmDialog("Delete this timer?", "This can't be undone.", &s.confirmTimerDelete, "Delete") == ConfirmResult::Confirmed)
    removeCountdownTimer(s.deletingTimerId);
}

}  // namespace

SHIBA_SCREEN("clock", drawClock);

}  // namespace shiba::ui::clock
