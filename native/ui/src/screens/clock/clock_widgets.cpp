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
  // Pill: padding 8px 14px, info column (name 13px / 650 max 180px, value 12px), max-width 300.
  struct Pill {
    std::string name, value;
    float w;
  };
  std::vector<Pill> pills;
  float maxW = 0;
  for (const Soon& s : soon) {
    Pill p;
    p.name = ellipsize(s.alarm->name, 180.0f, 13.0f, 650);
    p.value = formatAlarmTime(s.alarm->hour, s.alarm->minute) + " · " + formatCountdown(s.ms);
    const float inner = std::max(textSize(p.name, 13.0f, 650).x, timers::tabularWidth(p.value, 12.0f, 400));
    p.w = std::min(300.0f, inner + 28.0f + 2.0f);
    maxW = std::max(maxW, p.w);
    pills.push_back(p);
  }
  const float pillH = 2.0f + 16.0f + 13.0f * 1.5f + 2.0f + 12.0f * 1.5f;
  const float gap = 12.0f;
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
    // :hover translateY(-4px) (200ms spring) and a deeper shadow (220ms).
    const float lift = tween(id, press.hovered ? -4.0f : 0.0f, 200, Ease::Spring);
    const float hoverT = tween(id + 1, press.hovered ? 1.0f : 0.0f, 220);
    const ImVec2 min(bb.Min.x, bb.Min.y + lift), max(bb.Max.x, bb.Max.y + lift);
    const float r = pillH * 0.5f;
    Shadow md = t.shadowMd;
    md.color = withAlpha(md.color, 1.0f - hoverT);
    drawShadow(dl, min, max, r, md);
    if (hoverT > 0) drawShadow(dl, min, max, r, Shadow{16.0f, 32.0f, rgba(0, 0, 0, 0.35f * hoverT)});
    dl->AddRectFilled(min, max, t.surface, r);
    dl->AddRect(min, max, t.cardBorder, r, 1.0f);
    drawText(dl, ImVec2(min.x + 15.0f, min.y + 9.0f), p.name, TextStyle{13.0f, 650, t.textPrimary, 1.5f});
    timers::drawTabular(dl, ImVec2(min.x + 15.0f, min.y + 9.0f + 13.0f * 1.5f + 2.0f), p.value,
                        TextStyle{12.0f, 400, t.textTertiary, 1.5f});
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
