// pages/TimeTracker.tsx + TimeTracker.css.
//
// Screenshot states (SHIBA_DEBUG_STATE): timers.create, timers.edit,
// timers.delete, timers.run, timers.run-edit, timers.reset. edit/run use the
// first timer; timers.run-<n> picks the n-th (0-based).
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <string>

#include <nlohmann/json.hpp>

#include "screens/timers/controls.hpp"
#include "screens/timers/timers_state.hpp"
#include "screens/timers/timers_ui.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::timers {
namespace {

struct Screen {
  TimerForm form;
  TimerRun run;
  nlohmann::json lastState;
  int lastFrame = -10;
  bool debugApplied = false;
};

Screen& screen() {
  static Screen s;
  return s;
}

void applyDebugState(Screen& s, const TimersState& st) {
  if (s.debugApplied || st.loading) return;
  s.debugApplied = true;
  const char* env = std::getenv("SHIBA_DEBUG_STATE");
  if (!env) return;
  const std::string v = env;
  if (v.rfind("timers.", 0) != 0) return;
  const std::string what = v.substr(7);
  if (what == "create") {
    openCreateForm(s.form);
    return;
  }
  if (st.timers.empty()) return;
  size_t idx = 0;
  if (what.rfind("run-", 0) == 0 && what != "run-edit") idx = std::min<size_t>(std::strtoul(what.c_str() + 4, nullptr, 10), st.timers.size() - 1);
  const Timer& first = st.timers[idx];
  if (what == "edit" || what == "delete") {
    openEditForm(s.form, first);
    s.form.confirmingDelete = what == "delete";
  } else if (what.rfind("run", 0) == 0 || what == "reset") {
    openRunModal(s.run, first.id);
    if (what == "run-edit") {
      const ClockParts p = formatClock(static_cast<double>(first.accumulatedMs));
      s.run.draft[0] = p.hh;
      s.run.draft[1] = p.mm;
      s.run.draft[2] = p.ss;
      s.run.editing = true;
    }
    s.run.confirmingReset = what == "reset";
  }
}

void drawTimeTracker(const Route& route) {
  Screen& s = screen();
  const TimersState& st = useTimers();
  const TimeMs now = core::nowMs();

  // Deep link (location.state.openTimerId): re-applied on every navigation;
  // re-entering the screen counts as a new navigation.
  const int frame = ImGui::GetFrameCount();
  if (frame - s.lastFrame > 1) s.lastState = nullptr;
  s.lastFrame = frame;
  if (route.state != s.lastState) {
    s.lastState = route.state;
    if (route.state.is_object() && route.state.contains("openTimerId") && route.state["openTimerId"].is_string())
      openRunModal(s.run, route.state["openTimerId"].get<std::string>());
  }
  applyDebugState(s, st);

  pageHeader("Time Tracker", "Create timers, run them, and review your stats.", [&] {
    if (button("New Timer##tt-header", ButtonOptions{ButtonVariant::Primary, IconId::Plus})) openCreateForm(s.form);
  });

  if (!st.loading && st.timers.empty()) {
    emptyState("No timers yet", "Create your first timer to start tracking time on a task or project.", [&] {
      if (button("New Timer##tt-empty", ButtonOptions{ButtonVariant::Secondary, IconId::Plus})) openCreateForm(s.form);
    });
  }

  int nextTick = INT_MAX;
  if (!st.timers.empty()) {
    // .timer-grid: repeat(auto-fill, minmax(240px, 1fr)), gap 14px; rows stretch to the tallest card.
    constexpr float kGap = space::x4;  // between cards
    const float avail = ImGui::GetContentRegionAvail().x;
    const int cols = gridColumns(avail, 240.0f, kGap);
    const float colW = std::floor((avail - kGap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const bool windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_None);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const ImRect clip = window->ClipRect;

    ImDrawListSplitter split;
    split.Split(window->DrawList, 2);
    // Hovered card on top (z-index: 1) so its lift, ring and shadow overlap the neighbours.
    std::vector<std::pair<const Timer*, ImRect>> cells;
    float y = origin.y;
    const std::vector<Timer> timers = st.timers;  // card actions may change the list
    for (size_t row = 0; row * cols < timers.size(); ++row) {
      float rowH = 0;
      for (size_t c = 0; c < static_cast<size_t>(cols) && row * cols + c < timers.size(); ++c)
        rowH = std::max(rowH, timerCardHeight(timers[row * cols + c], colW));
      for (size_t c = 0; c < static_cast<size_t>(cols) && row * cols + c < timers.size(); ++c) {
        const float x = origin.x + static_cast<float>(c) * (colW + kGap);
        cells.emplace_back(&timers[row * cols + c], ImRect(ImVec2(x, y), ImVec2(x + colW, y + rowH)));
      }
      y += rowH + kGap;
    }
    const float totalH = y - kGap - origin.y;

    CardAction action = CardAction::None;
    std::string actionId;
    for (auto& [timer, rect] : cells) {
      const bool hovered = windowHovered && rect.Contains(mouse);
      split.SetCurrentChannel(window->DrawList, hovered ? 1 : 0);
      const CardAction a = timerCard(*timer, now, rect.Min, rect.GetWidth(), rect.GetHeight(), hovered);
      if (a != CardAction::None) {
        action = a;
        actionId = timer->id;
      }
      if (timer->runningSince && rect.Overlaps(clip)) nextTick = std::min(nextTick, msUntilNextSecond(*timer, now));
    }
    split.Merge(window->DrawList);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(avail, totalH));

    if (action == CardAction::Open) openRunModal(s.run, actionId);
    if (action == CardAction::Edit) {
      if (const Timer* t = findTimer(actionId)) openEditForm(s.form, *t);
    }
  }

  // A running timer on screen ticks once per second, aligned to the second.
  if (nextTick != INT_MAX) requestRedrawIn(std::clamp(nextTick, 16, 1000));

  timerFormModal(s.form);
  timerRunModal(s.run, now);
}

}  // namespace

SHIBA_SCREEN("time-tracker", drawTimeTracker);

}  // namespace shiba::ui::timers
