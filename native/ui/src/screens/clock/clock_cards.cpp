// features/clock/AlarmRow.tsx + .css and CountdownTimerCard.tsx + .css.
#include <algorithm>
#include <cmath>
#include <string>

#include "screens/clock/alarm_math.hpp"
#include "screens/clock/clock_ui.hpp"
#include "screens/timers/controls.hpp"
#include "screens/timers/timers_state.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::clock {
namespace {

using timers::Press;
using timers::pressable;

// A round "×" button (alarm-row__delete 26px/18px, countdown-card__delete 22px/16px).
bool closeButton(const char* id, ImVec2 min, float size, float fontSize, ImU32 hoverBg) {
  const Tokens& t = tokens();
  const ImRect bb(min, ImVec2(min.x + size, min.y + size));
  const Press p = pressable(id, bb);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (p.hovered) dl->AddCircleFilled(bb.GetCenter(), size * 0.5f, hoverBg, 32);
  const ImVec2 ts = textSize("×", fontSize, 400);
  pushFont(fontSize, 400);
  dl->AddText(ImVec2(std::round(bb.GetCenter().x - ts.x * 0.5f), std::round(bb.GetCenter().y - ts.y * 0.5f)),
              p.hovered ? t.danger : t.textTertiary, "×");
  popFont();
  return p.pressed;
}

}  // namespace

// ---- AlarmRow ------------------------------------------------------------------------

// padding 10px 6px; content = max(time 22*1.5, name 13*1.5 + 2 + detail 11.5*1.5); border-bottom 1px.
constexpr float kAlarmMetaH = 13.0f * 1.5f + 2.0f + 11.5f * 1.5f;
float alarmRowHeight() { return std::round(kAlarmMetaH + 20.0f) + 1.0f; }

AlarmRowAction alarmRow(const Alarm& alarm, TimeMs now, ImVec2 rowMin, float rowW, bool last) {
  AlarmRowAction action = AlarmRowAction::None;
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float h = alarmRowHeight();
  const ImRect row(rowMin, ImVec2(rowMin.x + rowW, rowMin.y + h));
  ImGui::PushID(alarm.id.c_str());
  const int vtx = dl->VtxBuffer.Size;

  const bool hovered = ImGui::IsWindowHovered() && row.Contains(ImGui::GetIO().MousePos);
  const float hoverT = tween(ImGui::GetID("##row"), hovered ? 1.0f : 0.0f, 120);
  if (hoverT > 0) dl->AddRectFilled(row.Min, ImVec2(row.Max.x, row.Max.y - 1), withAlpha(t.surfaceHover, hoverT), t.radiusSm);
  if (!last) dl->AddLine(ImVec2(row.Min.x, row.Max.y - 0.5f), ImVec2(row.Max.x, row.Max.y - 0.5f), t.border);

  const float contentTop = row.Min.y + 10.0f;
  const float contentH = h - 21.0f;
  const float left = row.Min.x + 6.0f, right = row.Max.x - 6.0f;
  // Right side: toggle (40x24), gap 10, delete (26), gap 10.
  const float toggleX = right - 40.0f;
  const float deleteX = toggleX - 10.0f - 26.0f;
  const float bodyR = deleteX - 10.0f;

  // Body: time (22px / 650), gap 16, meta column.
  const std::string time = formatAlarmTime(alarm.hour, alarm.minute);
  const float timeLine = 22.0f * 1.5f;
  const float timeW = timers::drawTabular(dl, ImVec2(left, contentTop + (contentH - timeLine) * 0.5f), time,
                                          TextStyle{22.0f, 650, t.textPrimary, 1.5f});
  const float metaX = left + timeW + 16.0f;
  const float metaW = std::max(0.0f, bodyR - metaX);
  const float metaTop = contentTop + (contentH - kAlarmMetaH) * 0.5f;
  drawText(dl, ImVec2(metaX, metaTop), ellipsize(alarm.name, metaW, 13.0f, 600), TextStyle{13.0f, 600, t.textPrimary, 1.5f});
  std::string detail;
  if (alarm.repeat == AlarmRepeat::Weekly) {
    if (alarm.daysOfWeek.empty()) {
      detail = "Weekly";
    } else {
      for (size_t i = 0; i < alarm.daysOfWeek.size(); ++i) {
        const int d = alarm.daysOfWeek[i];
        if (i) detail += ", ";
        detail += (d >= 0 && d < 7) ? kWeekdayLabels[static_cast<size_t>(d)] : "";
      }
    }
  } else {
    detail = formatNextFire(alarm, now);
  }
  drawText(dl, ImVec2(metaX, metaTop + 13.0f * 1.5f + 2.0f), detail, TextStyle{11.5f, 400, t.textTertiary, 1.5f});

  const Press body = pressable("##body", ImRect(ImVec2(left, contentTop), ImVec2(bodyR, contentTop + contentH)));
  if (body.pressed) action = AlarmRowAction::Edit;

  if (closeButton("##delete", ImVec2(deleteX, contentTop + (contentH - 26.0f) * 0.5f), 26.0f, 18.0f, t.surfaceActive))
    action = AlarmRowAction::Delete;
  if (ImGui::IsItemHovered()) tooltip("Delete alarm");

  ImGui::SetCursorScreenPos(ImVec2(toggleX, contentTop + (contentH - 24.0f) * 0.5f));
  bool on = alarm.enabled;
  if (toggle("##toggle", &on)) action = AlarmRowAction::Toggle;

  // .alarm-row--off { opacity: 0.5 } (140ms transition).
  timers::fadeVertices(dl, vtx, tween(ImGui::GetID("##opacity"), alarm.enabled ? 1.0f : 0.5f, 140));
  ImGui::PopID();
  return action;
}

// ---- CountdownTimerCard --------------------------------------------------------------

// border 1 + padding 16 + top row 24 + gap 12 + clock 30*1.5 + gap 12 + progress 11*1.5 + gap 12 + controls 38 + padding 16 + border 1
float countdownCardHeight() { return 2.0f + 16.0f + 24.0f + 12.0f + 45.0f + 12.0f + 16.5f + 12.0f + 38.0f + 16.0f; }

int msUntilCountdownTick(const CountdownTimer& timer, TimeMs now) {
  if (timer.status != CountdownTimerStatus::Running || !timer.endsAt) return -1;
  const int64_t remaining = core::currentRemainingMs(timer, now);
  if (remaining <= 0) return 1000;
  return static_cast<int>(remaining % 1000) + 1;
}

CountdownAction countdownCard(const CountdownTimer& timer, TimeMs now, ImVec2 pos, float width, float highlight) {
  CountdownAction action = CountdownAction::None;
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::PushID(timer.id.c_str());
  const float h = countdownCardHeight();
  const ImVec2 min = pos, max(pos.x + width, pos.y + h);
  const bool finished = timer.status == CountdownTimerStatus::Finished;
  const bool running = timer.status == CountdownTimerStatus::Running;
  const float r = t.radiusMd;

  ImU32 border = t.border;
  if (finished) {
    border = t.accent;
    timers::drawRing(dl, min, max, r, 1.0f, t.accent);  // box-shadow: 0 0 0 1px accent
  }
  if (highlight >= 0.0f) {
    // countdown-card-flash: accent border + 2px 45% ring until 70%, then back to normal by 100%.
    const float k = highlight <= 0.7f ? 1.0f : 1.0f - ease(Ease::Ease, (highlight - 0.7f) / 0.3f);
    border = mix(t.accent, border, k);
    timers::drawRing(dl, min, max, r, 2.0f, withAlpha(t.accent, 0.45f * k));
  }
  dl->AddRectFilled(min, max, t.surface, r);
  dl->AddRect(min, max, border, r, 1.0f);

  const float x0 = min.x + 17.0f, x1 = max.x - 17.0f;
  float y = min.y + 17.0f;
  // Top row: name (flex 1, 13.5px / 650), pin (24), delete (22); gap 8.
  const float delX = x1 - 22.0f;
  const float pinX = delX - 8.0f - 24.0f;
  drawText(dl, ImVec2(x0, y + (24.0f - 13.5f * 1.5f) * 0.5f), ellipsize(timer.name, pinX - 8.0f - x0, 13.5f, 650),
           TextStyle{13.5f, 650, t.textPrimary, 1.5f});
  {
    const std::string key = "c:" + timer.id;
    const bool pinned = timers::isOverlayPinned(key);
    const ImRect bb(ImVec2(pinX, y), ImVec2(pinX + 24, y + 24));
    const Press p = pressable("##pin", bb);
    if (pinned)
      dl->AddCircleFilled(bb.GetCenter(), 12.0f, t.accent, 32);
    else if (p.hovered)
      dl->AddCircleFilled(bb.GetCenter(), 12.0f, t.surfaceHover, 32);
    drawIcon(dl, IconId::Pin, ImVec2(pinX + 5, y + 5), 14.0f, pinned ? t.accentContrast : (p.hovered ? t.textPrimary : t.textTertiary));
    if (p.hovered) tooltip(pinned ? "Unpin from overlay" : "Pin to overlay");
    if (p.pressed) timers::toggleOverlayPin(key);
  }
  if (closeButton("##delete", ImVec2(delX, y + 1.0f), 22.0f, 16.0f, t.surfaceHover)) action = CountdownAction::Delete;
  if (ImGui::IsItemHovered()) tooltip("Delete timer");
  y += 24.0f + 12.0f;

  // Clock: 30px / 700, centred, tabular.
  const int64_t remaining = core::currentRemainingMs(timer, now);
  const ClockParts clock = formatClock(static_cast<double>(remaining));
  const std::string clockText = clock.hh + ":" + clock.mm + ":" + clock.ss;
  const float cw = timers::tabularWidth(clockText, 30.0f, 700);
  timers::drawTabular(dl, ImVec2(std::round((x0 + x1 - cw) * 0.5f), y), clockText, TextStyle{30.0f, 700, t.textPrimary, 1.5f});
  y += 45.0f + 12.0f;

  // ProgressBar (percent elapsed), "Time's up" once finished.
  const float percent = timer.durationMs > 0
                            ? static_cast<float>(timer.durationMs - remaining) / static_cast<float>(timer.durationMs) * 100.0f
                            : 0.0f;
  ImGui::SetCursorScreenPos(ImVec2(x0, y));
  ImGui::PushClipRect(ImVec2(x0, y), ImVec2(x1, y + 16.5f), true);
  ImGui::BeginGroup();
  {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    const float saved = w->WorkRect.Max.x, savedC = w->ContentRegionRect.Max.x;
    w->WorkRect.Max.x = x1;
    w->ContentRegionRect.Max.x = x1;
    static const std::string kTimesUp = "Time's up";
    progressBar(percent, finished ? &kTimesUp : nullptr, "##progress");
    w->WorkRect.Max.x = saved;
    w->ContentRegionRect.Max.x = savedC;
  }
  ImGui::EndGroup();
  ImGui::PopClipRect();
  y += 16.5f + 12.0f;

  // Controls: restart (sunken) + play/pause (accent gradient), 38px, gap 10, centred.
  const float cx = (x0 + x1) * 0.5f;
  {
    const ImRect bb(ImVec2(std::round(cx - 5.0f - 38.0f), y), ImVec2(std::round(cx - 5.0f), y + 38.0f));
    const Press p = pressable("##restart", bb);
    dl->AddCircleFilled(bb.GetCenter(), 19.0f, p.hovered ? t.surfaceHover : t.surfaceSunken, 40);
    drawIcon(dl, IconId::Restart, ImVec2(bb.Min.x + 11, bb.Min.y + 11), 16.0f, t.textPrimary);
    if (p.hovered) tooltip("Restart timer");
    if (p.pressed) action = CountdownAction::Restart;
  }
  {
    const ImRect bb(ImVec2(std::round(cx + 5.0f), y), ImVec2(std::round(cx + 5.0f) + 38.0f, y + 38.0f));
    const Press p = pressable("##play", bb);
    const float a = p.hovered ? 0.9f : 1.0f;
    fillRoundedGradient(dl, bb.Min, bb.Max, 19.0f, 135.0f, withAlpha(t.accent, a), withAlpha(t.accent2, a));
    drawIcon(dl, running ? IconId::Pause : IconId::Play, ImVec2(bb.Min.x + 11, bb.Min.y + 11), 16.0f, withAlpha(t.accentContrast, a));
    if (p.hovered) tooltip(running ? "Pause timer" : "Play timer");
    if (p.pressed) action = running ? CountdownAction::Pause : CountdownAction::Play;
  }
  ImGui::PopID();
  return action;
}

}  // namespace shiba::ui::clock
