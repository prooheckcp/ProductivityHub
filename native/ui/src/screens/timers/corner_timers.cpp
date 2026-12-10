// CornerTimers.tsx, variant 'app': the in-app corner (bottom-right floating
// widget, lowest in the stack) lists every timer or countdown that is pinned OR
// running. Click a card to open it; play/pause and pin/unpin act in place. The
// desktop overlay (ui/src/overlay) is the 'overlay' variant: pinned only.
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "screens/timers/controls.hpp"
#include "screens/timers/timer_images.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/icons.hpp"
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

std::atomic<bool> g_dirty{true};
std::vector<Timer> g_timers;
std::vector<CountdownTimer> g_countdowns;
std::set<std::string> g_pins;

struct Item {
  std::string key;
  bool isTimer = true;
  std::string id;
  std::string name;
  Opt<std::string> imagePath;
  bool running = false;
  bool pinned = false;
  int64_t ms = 0;
};

void refresh() {
  if (!g_dirty.exchange(false)) return;
  auto db = app().db();
  if (!db) {
    g_timers.clear();
    g_countdowns.clear();
    g_pins.clear();
    return;
  }
  g_timers = core::listTimers(*db);
  g_countdowns = core::listCountdownTimers(*db);
  const auto pins = core::listOverlayPins(*db);
  g_pins = std::set<std::string>(pins.begin(), pins.end());
}

std::vector<Item> items(int64_t now) {
  std::vector<Item> out;
  for (const auto& t : g_timers) {
    Item it{"t:" + t.id, true, t.id, t.name, t.imagePath, t.runningSince.has_value(), false, core::currentElapsedMs(t, now)};
    it.pinned = g_pins.count(it.key) > 0;
    if (it.pinned || it.running) out.push_back(std::move(it));
  }
  for (const auto& c : g_countdowns) {
    Item it{"c:" + c.id, false, c.id, c.name, std::nullopt, c.status == CountdownTimerStatus::Running, false,
            core::currentRemainingMs(c, now)};
    it.pinned = g_pins.count(it.key) > 0;
    if (it.pinned || it.running) out.push_back(std::move(it));
  }
  return out;
}

void togglePlay(const Item& item) {
  auto db = app().db();
  if (!db) return;
  if (item.isTimer) {
    auto updated = item.running ? core::pauseTimer(*db, item.id) : core::startTimer(*db, item.id);
    if (updated)
      for (auto& t : g_timers)
        if (t.id == item.id) t = *updated;
  } else {
    auto updated = item.running ? core::pauseCountdownTimer(*db, item.id) : core::startCountdownTimer(*db, item.id);
    if (updated)
      for (auto& c : g_countdowns)
        if (c.id == item.id) c = *updated;
  }
  requestRedraw();
}

void setPinned(const std::string& key, bool pinned) {
  if (pinned) g_pins.insert(key);
  else g_pins.erase(key);
  if (auto db = app().db()) core::setOverlayPin(*db, key, pinned);
  requestRedraw();
}

bool drawCornerTimers() {
  refresh();
  const int64_t now = core::nowMs();
  const std::vector<Item> list = items(now);
  if (list.empty()) return false;
  // Running clocks tick on the second.
  if (std::any_of(list.begin(), list.end(), [](const Item& i) { return i.running; }))
    requestRedrawIn(static_cast<int>(1000 - now % 1000) + 5);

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
    const Item& item = list[i];
    const float y = origin.y + totalH - kCardH * static_cast<float>(i + 1) - kGap * static_cast<float>(i);
    const ImVec2 min(origin.x, y), max(origin.x + kCardW, y + kCardH);
    const ImVec2 pinMin(max.x - 1 - 12 - kBtn, min.y + (kCardH - kBtn) * 0.5f);
    const ImVec2 playMin(pinMin.x - 10 - kBtn, pinMin.y);
    const ImRect pinBB(pinMin, ImVec2(pinMin.x + kBtn, pinMin.y + kBtn));
    const ImRect playBB(playMin, ImVec2(playMin.x + kBtn, playMin.y + kBtn));

    ImGui::PushID(item.key.c_str());
    // The buttons are submitted before the card body, so they always own the
    // hover and the click over their own rects (no same-frame hover race).
    const timers::Press play = timers::pressable("play", playBB);
    if (play.hovered) tooltip(item.running ? "Pause" : "Resume");
    const timers::Press pin = timers::pressable("pin", pinBB);
    if (pin.hovered) tooltip(item.pinned ? "Unpin from overlay" : "Pin to overlay");
    const timers::Press body = timers::pressable("body", ImRect(min, max));
    if (body.hovered) tooltip("Open in app");
    ImGui::PopID();
    const bool cardHover = body.hovered || play.hovered || pin.hovered;

    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = 10.0f;
    gs.elevation = cardHover ? 0.6f : 0.0f;
    glassPanel(dl, min, max, gs);
    if (cardHover) dl->AddRect(min, max, setAlpha(t.accentText, 0.5f), 10.0f, 1.0f);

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
      togglePlay(item);
    } else if (pin.pressed) {
      setPinned(item.key, !item.pinned);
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
    auto& bus = core::EventBus::instance();
    for (const char* topic : {core::topics::kTimersChanged, core::topics::kClockChanged,
                              core::topics::kOverlayPinsChanged, core::topics::kIdentityChanged})
      bus.subscribe(topic, [](const nlohmann::json&) {
        g_dirty = true;
        requestRedraw();
      });
    addFloatingWidget("corner-timers", kOrder, drawCornerTimers);
  });
  return true;
}();

}  // namespace
}  // namespace shiba::ui
