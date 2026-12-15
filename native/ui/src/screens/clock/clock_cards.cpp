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

// A round delete button (alarm-row__delete 26px, countdown-card__delete 22px):
// tertiary × icon, dangerSoft pill + danger icon on hover.
bool closeButton(const char* id, ImVec2 min, float size, float iconSize) {
  const Tokens& t = tokens();
  const ImRect bb(min, ImVec2(min.x + size, min.y + size));
  const Press p = pressable(id, bb);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiID gid = ImGui::GetID(id);
  const float hoverT = tween(ImHashStr("hover", 0, gid), p.hovered ? 1.0f : 0.0f, 140, Ease::Ease);
  if (hoverT > 0) dl->AddCircleFilled(bb.GetCenter(), size * 0.5f, withAlpha(t.dangerSoft, hoverT), 32);
  const float o = std::round((size - iconSize) * 0.5f);
  drawIcon(dl, IconId::Close, ImVec2(min.x + o, min.y + o), iconSize, mix(t.danger, t.textTertiary, hoverT));
  return p.pressed;
}

}  // namespace

// ---- AlarmRow ------------------------------------------------------------------------

// padding 10px 6px; content = max(time, name (subheading) + 2 + detail (caption)); border-bottom 1px.
float alarmMetaH() { return lineBox(tokens().type.subheading) + 2.0f + lineBox(tokens().type.caption); }
float alarmRowHeight() { return std::round(std::max(alarmMetaH(), lineBox(tokens().type.stat)) + 20.0f) + 1.0f; }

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
  if (hoverT > 0) dl->AddRectFilled(row.Min, ImVec2(row.Max.x, row.Max.y - 1), withAlpha(t.fillHover, hoverT), t.radiusMd);
  if (!last) dl->AddLine(ImVec2(row.Min.x + 6.0f, row.Max.y - 0.5f), ImVec2(row.Max.x - 6.0f, row.Max.y - 0.5f), t.hairline);

  const float contentTop = row.Min.y + 10.0f;
  const float contentH = h - 21.0f;
  const float left = row.Min.x + 6.0f, right = row.Max.x - 6.0f;
  // Right side: toggle (40x24), gap 10, delete (26), gap 10.
  const float toggleX = right - 40.0f;
  const float deleteX = toggleX - 10.0f - 26.0f;
  const float bodyR = deleteX - 10.0f;

  // Body: time (22px / 650), gap 16, meta column.
  const std::string time = formatAlarmTime(alarm.hour, alarm.minute);
  const TextStyle& ts = t.type.stat;  // 22/650 tabular
  const float timeW = drawText(dl, ImVec2(left, std::round(contentTop + (contentH - lineBox(ts)) * 0.5f)), time, ts);
  const float metaX = left + timeW + 16.0f;
  const float metaW = std::max(0.0f, bodyR - metaX);
  const float metaTop = std::round(contentTop + (contentH - alarmMetaH()) * 0.5f);
  drawText(dl, ImVec2(metaX, metaTop), ellipsize(alarm.name, metaW, t.type.subheading), t.type.subheading);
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
  drawText(dl, ImVec2(metaX, metaTop + lineBox(t.type.subheading) + 2.0f), ellipsize(detail, metaW, t.type.caption), t.type.caption);

  const Press body = pressable("##body", ImRect(ImVec2(left, contentTop), ImVec2(bodyR, contentTop + contentH)));
  if (body.pressed) action = AlarmRowAction::Edit;

  if (closeButton("##delete", ImVec2(deleteX, std::round(contentTop + (contentH - 26.0f) * 0.5f)), 26.0f, 14.0f))
    action = AlarmRowAction::Delete;
  if (ImGui::IsItemHovered()) tooltip("Delete alarm");

  ImGui::SetCursorScreenPos(ImVec2(toggleX, std::round(contentTop + (contentH - 24.0f) * 0.5f)));
  bool on = alarm.enabled;
  if (toggle("##toggle", &on)) action = AlarmRowAction::Toggle;

  // .alarm-row--off { opacity: 0.5 } (140ms transition).
  timers::fadeVertices(dl, vtx, tween(ImGui::GetID("##opacity"), alarm.enabled ? 1.0f : 0.5f, 140));
  ImGui::PopID();
  return action;
}

// ---- CountdownTimerCard --------------------------------------------------------------

// border 1 + padding 16 + top row 24 + gap 12 + clock 45 + gap 12 + progress 16.5 + gap 12 + controls 38 + padding 16 + border 1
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
  const float r = t.radiusLg;

  // Glass card. Finished: accent border + 1px ring; deep-link flash: accent
  // border + a 3px focus ring that fades out over the last 30%.
  GlassStyle gs;
  gs.rounding = r;
  glassPanel(dl, min, max, gs);
  float accentK = finished ? 1.0f : 0.0f;
  if (finished) timers::drawRing(dl, min, max, r, 1.0f, setAlpha(t.accentText, 0.55f));
  if (highlight >= 0.0f) {
    const float k = highlight <= 0.7f ? 1.0f : 1.0f - ease(Ease::Ease, (highlight - 0.7f) / 0.3f);
    accentK = std::max(accentK, k);
    timers::drawRing(dl, min, max, r, 3.0f, withAlpha(t.focusRing, k));
  }
  if (accentK > 0) dl->AddRect(min, max, withAlpha(setAlpha(t.accentText, 0.8f), accentK), r, 1.0f);

  const float x0 = min.x + 17.0f, x1 = max.x - 17.0f;
  float y = min.y + 17.0f;
  // Top row: name (flex 1, 13.5px / 650), pin (24), delete (22); gap 8.
  const float delX = x1 - 22.0f;
  const float pinX = delX - 8.0f - 24.0f;
  drawText(dl, ImVec2(x0, std::round(y + (24.0f - lineBox(t.type.subheading)) * 0.5f)),
           ellipsize(timer.name, pinX - 8.0f - x0, t.type.subheading), t.type.subheading);
  {
    const std::string key = "c:" + timer.id;
    const bool pinned = timers::isOverlayPinned(key);
    const ImRect bb(ImVec2(pinX, y), ImVec2(pinX + 24, y + 24));
    const Press p = pressable("##pin", bb);
    const float hoverT = tween(ImHashStr("pin-hover", 0, ImGui::GetID("##pin")), p.hovered ? 1.0f : 0.0f, 140, Ease::Ease);
    if (pinned) {
      fillAccentSheen(dl, bb.Min, bb.Max, 12.0f);
      if (hoverT > 0) dl->AddCircleFilled(bb.GetCenter(), 12.0f, setAlpha(IM_COL32_WHITE, 0.10f * hoverT), 32);
    } else if (hoverT > 0) {
      dl->AddCircleFilled(bb.GetCenter(), 12.0f, withAlpha(t.fillHover, hoverT), 32);
    }
    drawIcon(dl, IconId::Pin, ImVec2(pinX + 5, y + 5), 14.0f, pinned ? t.accentContrast : mix(t.textPrimary, t.textTertiary, hoverT));
    if (p.hovered) tooltip(pinned ? "Unpin from overlay" : "Pin to overlay");
    if (p.pressed) timers::toggleOverlayPin(key);
  }
  if (closeButton("##delete", ImVec2(delX, y + 1.0f), 22.0f, 13.0f)) action = CountdownAction::Delete;
  if (ImGui::IsItemHovered()) tooltip("Delete timer");
  y += 24.0f + 12.0f;

  // Clock: the display style (tabular), centred in its 45px row.
  const int64_t remaining = core::currentRemainingMs(timer, now);
  const ClockParts clock = formatClock(static_cast<double>(remaining));
  const std::string clockText = clock.hh + ":" + clock.mm + ":" + clock.ss;
  TextStyle cs = t.type.display;
  if (finished) cs.color = t.accentText;
  const float cw = textSize(clockText, cs).x;
  drawText(dl, ImVec2(std::round((x0 + x1 - cw) * 0.5f), std::round(y + (45.0f - lineBox(cs)) * 0.5f)), clockText, cs);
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

  // Controls: restart (secondary) + play/pause (primary accent), 38px, gap 10, centred.
  const float cx = (x0 + x1) * 0.5f;
  {
    const ImRect bb(ImVec2(std::round(cx - 5.0f - 38.0f), y), ImVec2(std::round(cx - 5.0f), y + 38.0f));
    const Press p = pressable("##restart", bb);
    timers::drawRoundSoft(dl, bb, ImGui::GetID("##restart"), p);
    drawIcon(dl, IconId::Restart, ImVec2(bb.Min.x + 11, bb.Min.y + 11), 16.0f, t.textPrimary);
    if (p.hovered) tooltip("Restart timer");
    if (p.pressed) action = CountdownAction::Restart;
  }
  {
    const ImRect bb(ImVec2(std::round(cx + 5.0f), y), ImVec2(std::round(cx + 5.0f) + 38.0f, y + 38.0f));
    const Press p = pressable("##play", bb);
    timers::drawRoundAccent(dl, bb, ImGui::GetID("##play"), p);
    drawIcon(dl, running ? IconId::Pause : IconId::Play, ImVec2(bb.Min.x + 11, bb.Min.y + 11), 16.0f, t.accentContrast);
    if (p.hovered) tooltip(running ? "Pause timer" : "Play timer");
    if (p.pressed) action = running ? CountdownAction::Pause : CountdownAction::Play;
  }
  ImGui::PopID();
  return action;
}

}  // namespace shiba::ui::clock
