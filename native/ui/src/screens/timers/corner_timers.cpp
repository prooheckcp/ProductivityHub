// CornerTimers.tsx, variant 'app': the in-app corner (bottom-right floating
// widget, lowest in the stack) lists every timer or countdown that is pinned OR
// running. Click a card to open it; play/pause and pin/unpin act in place. The
// desktop overlay (ui/src/overlay) is the 'overlay' variant: pinned only.
#include <imgui_internal.h>

#include <algorithm>
#include <string>
#include <vector>

#include "screens/timers/controls.hpp"
#include "screens/timers/timer_images.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/quick_timers.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/floating_widgets.hpp"
#include "shiba/ui/widgets/form.hpp"

namespace shiba::ui {
namespace {

// Below the clock widgets (order 10): .floating-widgets is column-reverse and
// CornerTimers is its first child, so it sits lowest.
constexpr int kOrder = 0;
constexpr float kCardW = 288.0f, kCardH = 58.0f, kGap = 10.0f, kBtn = 32.0f;

std::vector<quick::Item> items(int64_t now) {
  std::vector<quick::Item> out = quick::all(now);
  // Pinned timers are in one place at a time: on the desktop overlay while it
  // shows, here otherwise.
  const bool onDesktop = quick::overlayShowing();
  std::erase_if(out, [&](const quick::Item& i) { return i.pinned ? onDesktop : !i.running; });
  return out;
}

bool drawCornerTimers() {
  const std::vector<quick::Item> list = items(core::nowMs());
  if (list.empty()) return false;
  // Running clocks tick on the second.
  if (const int tick = quick::msToNextTick(list); tick >= 0) requestRedrawIn(tick);

  const Tokens& t = tokens();
  const float n = static_cast<float>(list.size());
  const float totalH = kCardH * n + kGap * (n - 1.0f);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(kCardW, totalH));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRectFullScreen();

  TextStyle nameStyle;
  nameStyle.size = 13.0f;
  nameStyle.weight = 600;
  nameStyle.color = t.textPrimary;
  TextStyle clockStyle;
  clockStyle.size = 12.0f;
  clockStyle.color = t.textSecondary;
  clockStyle.tabular = true;

  // column-reverse: the first item sits at the bottom.
  for (size_t i = 0; i < list.size(); ++i) {
    const quick::Item& item = list[i];
    const float y = origin.y + totalH - kCardH * static_cast<float>(i + 1) - kGap * static_cast<float>(i);
    const ImVec2 min(origin.x, y), max(origin.x + kCardW, y + kCardH);
    const ImVec2 pinMin(max.x - 1 - 12 - kBtn, min.y + (kCardH - kBtn) * 0.5f);
    const ImVec2 playMin(pinMin.x - 10 - kBtn, pinMin.y);
    const ImRect pinBB(pinMin, ImVec2(pinMin.x + kBtn, pinMin.y + kBtn));
    const ImRect playBB(playMin, ImVec2(playMin.x + kBtn, playMin.y + kBtn));

    ImGui::PushID(item.key.c_str());
    // The buttons are submitted before the card body, so they always own the
    // hover and the click over their own rects (no same-frame hover race); the
    // strip around them does nothing, so a near miss never opens the timer.
    const timers::Press play = timers::pressable("play", playBB);
    if (play.hovered) tooltip(item.running ? "Pause" : "Resume");
    const timers::Press pin = timers::pressable("pin", pinBB);
    if (pin.hovered) tooltip(item.pinned ? "Unpin from overlay" : "Pin to overlay");
    const timers::Press body = timers::pressable("body", ImRect(min, ImVec2(playMin.x - 8.0f, max.y)));
    if (body.hovered) tooltip("Open in app");
    ImGui::PopID();
    const bool cardHover = body.hovered || play.hovered || pin.hovered;

    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = 10.0f;
    gs.elevation = cardHover ? 0.6f : 0.0f;
    glassPanel(dl, min, max, gs);
    if (body.hovered) dl->AddRect(min, max, setAlpha(t.accentText, 0.5f), 10.0f, 1.0f);

    // Cover: 40px, radius 8.
    const ImVec2 cMin(min.x + 9, min.y + 9), cMax(cMin.x + 40, cMin.y + 40);
    if (auto tex = timers::timerCover(item.imagePath))
      dl->AddImageRounded(tex->ref(), cMin, cMax, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 8.0f);

    // Name and clock.
    const float ix = cMax.x + 10.0f;
    const float colH = lineBox(nameStyle) + 2.0f + lineBox(clockStyle);
    const float iy = std::round(cMin.y + (40.0f - colH) * 0.5f);
    const float nameW = std::min(130.0f, playMin.x - 10.0f - ix);
    drawText(dl, ImVec2(ix, iy), ellipsize(item.name, nameW, nameStyle), nameStyle);
    float clockX = ix;
    const float clockTop = iy + lineBox(nameStyle) + 2.0f;
    if (item.running) {
      dl->AddCircleFilled(ImVec2(ix + 3.5f, clockTop + lineBox(clockStyle) * 0.5f), 3.5f, t.accentText, 16);
      clockX += 13.0f;
    }
    const ClockParts clock = formatClock(static_cast<double>(item.ms));
    drawText(dl, ImVec2(clockX, clockTop), clock.hh + ":" + clock.mm + ":" + clock.ss, clockStyle);

    // Play / pause: flat accent.
    fillAccentSheen(dl, playBB.Min, playBB.Max, t.radiusSm, play.hovered ? 0.85f : 1.0f);
    drawIcon(dl, item.running ? IconId::Pause : IconId::Play, ImVec2(playMin.x + 8.5f, playMin.y + 8.5f), 15.0f,
             t.accentContrast);
    // Pin: secondary; accent icon and border while pinned.
    dl->AddRectFilled(pinBB.Min, pinBB.Max, pin.hovered ? t.controlBgHover : t.controlBg, t.radiusSm);
    dl->AddRect(pinBB.Min, pinBB.Max, item.pinned ? setAlpha(t.accent, 0.6f) : t.inputBorder, t.radiusSm, 1.0f);
    drawIcon(dl, IconId::Pin, ImVec2(pinMin.x + 9, pinMin.y + 9), 14.0f,
             item.pinned ? t.accentText : (pin.hovered ? t.textPrimary : t.textSecondary));

    if (play.pressed) {
      quick::togglePlay(item.key);
    } else if (pin.pressed) {
      quick::setPinned(item.key, !item.pinned);
    } else if (body.pressed) {
      navigate(item.isTimer ? "/time-tracker" : "/clock/timers", {{"openTimerId", item.id}});
    }
  }
  dl->PopClipRect();
  return true;
}

// Registered on the first frame (MainQueue drains on the UI thread), as the
// clock widgets do.
const bool kRegistered = [] {
  core::MainQueue::instance().post([] {
    quick::init();
    addFloatingWidget("corner-timers", kOrder, drawCornerTimers);
  });
  return true;
}();

}  // namespace
}  // namespace shiba::ui
