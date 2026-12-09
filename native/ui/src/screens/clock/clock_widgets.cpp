// features/clock/ClockWidgets.tsx + ClockWidgets.css: the floating pills for
// alarms due within the hour (bottom-right stack, above the corner timers).
// Running countdowns render through CornerTimers, not here.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "screens/clock/alarm_math.hpp"
#include "screens/clock/clock_state.hpp"
#include "screens/timers/controls.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::clock {
namespace {

constexpr int64_t kOneHourMs = 60 * 60 * 1000;
// .floating-widgets is column-reverse: CornerTimers (first child) sits lowest.
// Corner timers should register with an order below this.
constexpr int kClockWidgetsOrder = 10;

bool drawClockWidgets() {
  const ClockState& st = useClock();
  const TimeMs now = core::nowMs();
  struct Soon {
    const Alarm* alarm;
    int64_t ms;
  };
  std::vector<Soon> soon;
  for (const Alarm& a : st.alarms) {
    const auto ms = msUntilNextFire(a, now);
    if (ms && *ms <= kOneHourMs) soon.push_back({&a, *ms});
  }
  const int64_t next = msUntilAlarmTextChanges(st.alarms, now);
  if (next >= 0) requestRedrawIn(static_cast<int>(std::clamp<int64_t>(next, 16, 60000)));
  if (soon.empty()) return false;

  const Tokens& t = tokens();
  // Pill: padding 8px 14px, info column (name subheading max 180px, value caption tabular), max-width 300.
  const TextStyle& ns = t.type.subheading;
  TextStyle vs = t.type.caption;
  vs.tabular = true;
  struct Pill {
    std::string name, value;
    float w;
  };
  std::vector<Pill> pills;
  float maxW = 0;
  for (const Soon& s : soon) {
    Pill p;
    p.name = ellipsize(s.alarm->name, 180.0f, ns);
    p.value = formatAlarmTime(s.alarm->hour, s.alarm->minute) + " · " + formatCountdown(s.ms);
    const float inner = std::max(textSize(p.name, ns).x, textSize(p.value, vs).x);
    p.w = std::min(300.0f, inner + 28.0f + 2.0f);
    maxW = std::max(maxW, p.w);
    pills.push_back(p);
  }
  const float pillH = std::round(2.0f + 16.0f + lineBox(ns) + 2.0f + lineBox(vs));
  const float gap = space::x3;
  const float totalH = pillH * static_cast<float>(pills.size()) + gap * static_cast<float>(pills.size() - 1);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(maxW, totalH));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRectFullScreen();  // shadows and the hover lift reach outside the auto-sized window
  // column-reverse: the first alarm sits at the bottom; align-items: flex-end.
  for (size_t i = 0; i < pills.size(); ++i) {
    const Pill& p = pills[i];
    const float y = origin.y + totalH - pillH * static_cast<float>(i + 1) - gap * static_cast<float>(i);
    const ImRect bb(ImVec2(origin.x + maxW - p.w, y), ImVec2(origin.x + maxW, y + pillH));
    ImGui::PushID(static_cast<int>(i));
    const timers::Press press = timers::pressable("##clock-widget", bb);
    const ImGuiID id = ImGui::GetID("##lift");
    ImGui::PopID();
    // Floating raised glass pill; hover lifts 2px with a deeper shadow (180ms).
    const float lift = std::round(tween(id, press.hovered ? -2.0f : 0.0f, 180, Ease::Ease));
    const float hoverT = tween(id + 1, press.hovered ? 1.0f : 0.0f, 160);
    const ImVec2 min(bb.Min.x, bb.Min.y + lift), max(bb.Max.x, bb.Max.y + lift);
    const float r = pillH * 0.5f;
    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = r;
    gs.elevation = 0.5f + 0.5f * hoverT;
    glassPanel(dl, min, max, gs);
    drawText(dl, ImVec2(min.x + 15.0f, min.y + 9.0f), p.name, ns);
    drawText(dl, ImVec2(min.x + 15.0f, min.y + 9.0f + lineBox(ns) + 2.0f), p.value, vs);
    if (press.pressed) navigate("/clock");
  }
  dl->PopClipRect();
  return true;
}

// Registered on the first frame (MainQueue drains on the UI thread), not from
// this static initialiser, so the floating-widget list is certainly constructed.
const bool kRegistered = [] {
  core::MainQueue::instance().post([] { addFloatingWidget("clock-widgets", kClockWidgetsOrder, drawClockWidgets); });
  return true;
}();

}  // namespace
}  // namespace shiba::ui::clock
