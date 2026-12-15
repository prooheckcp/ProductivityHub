// features/timers/TimerRunModal.tsx + TimerRunModal.css.
#include <algorithm>
#include <cmath>
#include <string>

#include "screens/timers/controls.hpp"
#include "screens/timers/timer_images.hpp"
#include "screens/timers/timers_state.hpp"
#include "screens/timers/timers_ui.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "widgets/util.hpp"

namespace shiba::ui::timers {
namespace {

constexpr float kWidth = 620.0f;
constexpr float kGap = 22.0f;  // .timer-run gap

double toNumber(const std::string& s) {
  if (s.empty()) return 0;
  try {
    return std::stod(s);
  } catch (...) {
    return 0;
  }
}

// .timer-run__clock-action: 36px round secondary button.
bool clockAction(const char* id, ImVec2 min, IconId icon) {
  const Tokens& t = tokens();
  const ImRect bb(min, ImVec2(min.x + 36, min.y + 36));
  const Press p = pressable(id, bb);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float alpha = ImGui::GetStyle().Alpha;
  drawRoundSoft(dl, bb, ImGui::GetID(id), p, alpha);
  drawIcon(dl, icon, ImVec2(min.x + 10, min.y + 10), 16.0f, detail::styleAlpha(t.textPrimary));
  return p.pressed;
}

// The hero clock (.timer-run__clock): 76px digits, the display style's weight and
// tracking scaled up. 76 is a layout size kept from the original screen.
constexpr float kHeroClock = 76.0f;
constexpr float kHeroCentis = 28.0f;

TextStyle heroStyle(float size, ImU32 color) {
  TextStyle s = tokens().type.display;
  s.letterSpacing = s.letterSpacing * size / s.size;
  s.size = size;
  s.lineHeight = 1.5f;
  s.color = color;
  s.tabular = true;
  return s;
}

}  // namespace

void openRunModal(TimerRun& run, const std::string& timerId) {
  run = TimerRun{};
  run.open = true;
  run.timerId = timerId;
}

void timerRunModal(TimerRun& run, TimeMs now) {
  const Timer* found = run.open ? findTimer(run.timerId) : nullptr;
  if (!found) {
    run.open = false;
    bool closed = false;
    beginModal("", &closed, ModalOptions{kWidth, "timer-run"});
    return;
  }
  const Timer timer = *found;  // actions below may reload the list
  const Tokens& t = tokens();
  const bool running = timer.runningSince.has_value();

  // The page clock ticks per second; while running, sample per frame so the
  // centiseconds move (TS: requestAnimationFrame). ~30 fps, only while open.
  const TimeMs fastNow = core::nowMs();
  if (running && !run.editing) requestRedrawIn(33);
  const ClockPartsWithCentis clock = formatClockWithCentis(static_cast<double>(core::currentElapsedMs(timer, running ? fastNow : now)));

  bool open = true;
  // The title is drawn below (.timer-run__title: the title style at stat size); the modal header stays empty.
  if (!beginModal("", &open, ModalOptions{kWidth, "timer-run"})) return;

  ImGuiWindow* body = ImGui::GetCurrentWindow();
  {
    // Header title over the popup's own draw list (the body child clips to itself).
    ImDrawList* pdl = body->ParentWindow ? body->ParentWindow->DrawList : body->DrawList;
    const float headerTop = body->Pos.y - 59.0f;
    pdl->PushClipRectFullScreen();
    TextStyle ts = t.type.title;
    ts.size = t.type.stat.size;
    ts.letterSpacing = t.type.stat.letterSpacing;
    ts.color = detail::styleAlpha(t.textPrimary);
    const float lineH = lineBox(ts);
    drawText(pdl, ImVec2(body->Pos.x + 18.0f, std::round(headerTop + 16.0f + (26.0f - lineH) * 0.5f)),
             ellipsize(timer.name, kWidth - 36 - 26 - 8, ts), ts);
    pdl->PopClipRect();
  }

  ImDrawList* dl = body->DrawList;
  const float avail = ImGui::GetContentRegionAvail().x;
  const float left = ImGui::GetCursorScreenPos().x;
  const float cx = left + avail * 0.5f;
  gap(space::x3);  // padding-top

  // Image: 220x220, radius-lg, shadow-md.
  {
    const ImVec2 min(std::round(cx - 110), ImGui::GetCursorScreenPos().y);
    const ImVec2 max(min.x + 220, min.y + 220);
    drawGlassShadow(dl, min, max, t.radiusLg, ImGui::GetStyle().Alpha, 0.5f);
    if (auto tex = timerCover(timer.imagePath)) drawImage(dl, *tex, min, max, ImageFit::Cover, t.radiusLg, detail::styleAlpha(IM_COL32_WHITE));
    dl->AddRect(min, max, detail::styleAlpha(t.glassBorder), t.radiusLg, 1.0f);
    ImGui::Dummy(ImVec2(avail, 220));
  }

  if (!timer.description.empty()) {
    gap(kGap);
    TextStyle ds = t.type.body;
    ds.color = detail::styleAlpha(t.textSecondary);
    const float natural = textSize(timer.description, ds).x + 1.0f;
    const float wrapW = std::min({420.0f, natural, avail - 16.0f});
    ds.wrap = true;
    ds.wrapWidth = wrapW;
    ds.align = 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(std::round(cx - wrapW * 0.5f), ImGui::GetCursorScreenPos().y));
    text(timer.description, ds);
  }

  gap(kGap);
  if (!run.editing) {
    // .timer-run__clock: baseline row of 76px/700 hh:mm:ss + 28px/600 .cs, padding 6px 10px.
    const std::string mainText = clock.hh + ":" + clock.mm + ":" + clock.ss;
    const std::string csText = "." + clock.cs;
    const TextStyle ms = heroStyle(kHeroClock, detail::styleAlpha(t.textPrimary));
    TextStyle cs = heroStyle(kHeroCentis, detail::styleAlpha(t.textTertiary));
    cs.weight = 600;
    const float mainW = textSize(mainText, ms).x;
    const float csW = textSize(csText, cs).x;
    const float w = mainW + 6.0f + csW + 20.0f, h = lineBox(ms) + 12.0f;
    const ImVec2 min(std::round(cx - w * 0.5f), ImGui::GetCursorScreenPos().y);
    const ImRect bb(min, ImVec2(min.x + w, min.y + h));
    ImGui::ItemSize(bb);
    const Press p = pressable("##clock", bb);
    // Click to edit: a soft hover pill shows it is interactive.
    const detail::Interaction in = detail::interaction(ImGui::GetID("##clock"), p.hovered, p.held);
    if (in.hover > 0) dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.fillHover, in.hover)), t.radiusLg);
    if (in.press > 0) dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.fillPressed, in.press)), t.radiusLg);
    const float top = min.y + 6.0f;
    const float baseline = top + baselineOffset(ms.size, ms.weight, ms.lineHeight);
    drawText(dl, ImVec2(min.x + 10, top), mainText, ms);
    drawText(dl, ImVec2(std::round(min.x + 10 + mainW + 6), std::round(baseline - baselineOffset(cs.size, cs.weight, cs.lineHeight))),
             csText, cs);
    if (p.pressed) {
      // handleEditStart: pause first so the draft is the frozen value.
      Timer paused = timer;
      if (running) {
        if (auto r = pauseTimer(timer.id)) paused = *r;
      }
      const ClockParts parts = formatClock(static_cast<double>(core::currentElapsedMs(paused, core::nowMs())));
      run.draft[0] = parts.hh;
      run.draft[1] = parts.mm;
      run.draft[2] = parts.ss;
      run.editing = true;
    }
  } else {
    // .timer-run__clock-edit: three 76px inputs (42px / 700), then confirm and cancel.
    const float rowW = 3 * 76.0f + 2 * 8.0f + 8.0f + 36.0f + 8.0f + 36.0f;
    const NumberFieldStyle ns{76.0f, 42.0f, 700, 4.0f, t.radiusMd, 4};
    const float inputH = 42.0f * 1.2f + 8.0f + 2.0f;
    const float rowTop = ImGui::GetCursorScreenPos().y;
    float x = std::round(cx - rowW * 0.5f);
    for (int i = 0; i < 3; ++i) {
      ImGui::SetCursorScreenPos(ImVec2(x, rowTop));
      ImGui::PushID(i);
      numberField("##seg", &run.draft[i], ns);
      ImGui::PopID();
      x += 76.0f + 8.0f;
    }
    const float by = rowTop + (inputH - 36.0f) * 0.5f;
    const bool confirm = clockAction("##confirm", ImVec2(x, by), IconId::Check);
    if (ImGui::IsItemHovered()) tooltip("Confirm new time");
    const bool cancel = clockAction("##cancel", ImVec2(x + 44.0f, by), IconId::Close);
    if (ImGui::IsItemHovered()) tooltip("Cancel editing");
    ImGui::SetCursorScreenPos(ImVec2(left, rowTop));
    ImGui::Dummy(ImVec2(avail, inputH));
    if (confirm) {
      const double ms = clockToMs(toNumber(run.draft[0]), toNumber(run.draft[1]), toNumber(run.draft[2]));
      setManualTime(timer.id, static_cast<int64_t>(ms));
      run.editing = false;
    } else if (cancel) {
      run.editing = false;
    }
  }

  gap(kGap);
  {
    // .timer-run__toggle: 72px circle, accent gradient, Play/Pause 26.
    const float top = ImGui::GetCursorScreenPos().y;
    const ImRect bb(ImVec2(std::round(cx - 36), top), ImVec2(std::round(cx - 36) + 72, top + 72));
    ImGui::ItemSize(ImRect(ImVec2(left, top), ImVec2(left + avail, top + 72)));
    const Press p = pressable("##toggle", bb, run.editing);
    const float alpha = ImGui::GetStyle().Alpha * (run.editing ? 0.45f : 1.0f);
    drawRoundAccent(dl, bb, ImGui::GetID("##toggle"), p, alpha);
    drawIcon(dl, running ? IconId::Pause : IconId::Play, ImVec2(bb.Min.x + 23, bb.Min.y + 23), 26.0f, withAlpha(t.accentContrast, alpha));
    if (p.pressed) {
      if (running)
        pauseTimer(timer.id);
      else
        startTimer(timer.id);
    }
  }
  gap(14);
  {
    // .timer-run__reset: a small ghost link, tertiary -> danger with a dangerSoft pill on hover.
    TextStyle rs = t.type.caption;
    rs.weight = 600;
    rs.lineHeight = 1.5f;
    const float tw = textSize("Reset", rs).x;
    const float top = ImGui::GetCursorScreenPos().y;
    const float h = lineBox(rs) + 8.0f;
    const float bx = std::round(cx - (tw + 20) * 0.5f);
    const ImRect bb(ImVec2(bx, top), ImVec2(bx + tw + 20, top + h));
    ImGui::ItemSize(ImRect(ImVec2(left, top), ImVec2(left + avail, top + h)));
    const Press p = pressable("##reset", bb);
    const detail::Interaction in = detail::interaction(ImGui::GetID("##reset"), p.hovered, p.held);
    if (in.hover > 0) dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.dangerSoft, in.hover)), h * 0.5f);
    rs.color = detail::styleAlpha(mix(t.danger, t.textTertiary, in.hover));
    drawText(dl, ImVec2(bb.Min.x + 10, top + 4), "Reset", rs);
    if (p.pressed) run.confirmingReset = true;
  }
  gap(space::x5);  // padding-bottom

  {
    const ConfirmResult r = confirmDialog("Reset this timer?",
                                          "This sets the timer back to zero. Your stats history for this timer is kept.",
                                          &run.confirmingReset, "Reset");
    if (r == ConfirmResult::Confirmed) {
      resetTimer(timer.id);
      run.editing = false;
    }
  }
  endModal();
  if (!open) run.open = false;
}

}  // namespace shiba::ui::timers
