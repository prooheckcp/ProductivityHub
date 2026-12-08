// features/clock/AlarmFormModal.tsx, CountdownTimerFormModal.tsx, ClockForms.css.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "screens/clock/alarm_math.hpp"
#include "screens/clock/clock_state.hpp"
#include "screens/clock/clock_ui.hpp"
#include "screens/timers/controls.hpp"
#include "shiba/ui/widgets.hpp"
#include "widgets/util.hpp"

namespace shiba::ui::clock {
namespace {

using timers::Press;
using timers::pressable;

// .clock-form__toggle / .clock-form__day: bordered buttons, the active one accent-styled.
enum class PillStyle { Toggle, Day };
bool pillButton(const char* id, const char* label, ImVec2 min, ImVec2 size, bool active, PillStyle style) {
  const Tokens& t = tokens();
  const ImRect bb(min, ImVec2(min.x + size.x, min.y + size.y));
  const Press p = pressable(id, bb);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float fontSize = style == PillStyle::Toggle ? 12.5f : 11.5f;
  ImU32 textCol = t.textSecondary;
  if (active && style == PillStyle::Day) {
    fillAccentGradient(dl, bb.Min, bb.Max, t.radiusSm);
    dl->AddRect(bb.Min, bb.Max, detail::styleAlpha(t.accent), t.radiusSm, 1.0f);
    textCol = t.accentContrast;
  } else if (active) {
    dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(t.surface), t.radiusSm);
    dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(withAlpha(t.accent, 0.10f)), t.radiusSm);
    dl->AddRect(bb.Min, bb.Max, detail::styleAlpha(t.accent), t.radiusSm, 1.0f);
    textCol = t.accent;
  } else {
    dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(p.hovered ? t.surfaceHover : t.surface), t.radiusSm);
    dl->AddRect(bb.Min, bb.Max, detail::styleAlpha(t.border), t.radiusSm, 1.0f);
  }
  const float tw = textSize(label, fontSize, 600).x;
  drawText(dl, ImVec2(std::round(bb.GetCenter().x - tw * 0.5f), bb.Min.y + (size.y - fontSize * 1.5f) * 0.5f), label,
           TextStyle{fontSize, 600, detail::styleAlpha(textCol), 1.5f});
  return p.pressed;
}

// <input type="time"> as Chromium draws it: "08:00 AM" with editable
// hour / minute / period segments (click a segment, type digits or use the
// arrow keys; A/P set the period).
void timeField(AlarmForm& form) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const float w = ImGui::GetContentRegionAvail().x;
  const float h = 12.5f * 1.5f + 16.0f + 2.0f;
  const ImVec2 min = window->DC.CursorPos;
  const ImRect bb(min, ImVec2(min.x + w, min.y + h));
  ImGui::ItemSize(bb);
  const ImGuiID fid = window->GetID("##time-field");
  ImGui::ItemAdd(bb, fid);
  ImDrawList* dl = window->DrawList;
  const bool focused = form.timeSegment >= 0;
  dl->AddRectFilled(bb.Min, bb.Max, detail::styleAlpha(t.surface), t.radiusSm);
  dl->AddRect(bb.Min, bb.Max, detail::styleAlpha(focused ? t.accent : t.border), t.radiusSm, 1.0f);
  if (focused)
    dl->AddRect(ImVec2(bb.Min.x - 2, bb.Min.y - 2), ImVec2(bb.Max.x + 2, bb.Max.y + 2),
                detail::styleAlpha(setAlpha(t.accent, 0.4f)), t.radiusSm + 2, 2.0f);

  const int displayHour = form.hour % 12 == 0 ? 12 : form.hour % 12;
  char hh[4], mm[4];
  std::snprintf(hh, sizeof hh, "%02d", displayHour);
  std::snprintf(mm, sizeof mm, "%02d", form.minute);
  const char* period = form.hour >= 12 ? "PM" : "AM";
  const char* segs[3] = {hh, mm, period};
  const TextStyle ts{12.5f, 550, detail::styleAlpha(t.textPrimary), 1.5f};
  float x = bb.Min.x + 11.0f;
  const float ty = bb.Min.y + 9.0f;
  int clicked = -1;
  for (int i = 0; i < 3; ++i) {
    const float sw = timers::tabularWidth(segs[i], ts.size, ts.weight);
    const ImRect sb(ImVec2(x - 1, ty), ImVec2(x + sw + 1, ty + 12.5f * 1.5f));
    ImGui::PushID(i);
    const Press p = pressable("##seg", sb);
    ImGui::PopID();
    if (p.pressed) clicked = i;
    if (form.timeSegment == i) dl->AddRectFilled(sb.Min, sb.Max, detail::styleAlpha(setAlpha(t.accent, 0.28f)), 2.0f);
    timers::drawTabular(dl, ImVec2(x, ty), segs[i], ts);
    x += sw;
    if (i == 0) x += timers::drawTabular(dl, ImVec2(x + 1, ty), ":", ts) + 2;
    if (i == 1) x += textSize(" ", ts.size, ts.weight).x + 2;
  }
  if (clicked >= 0) {
    form.timeSegment = clicked;
    form.timeTyped.clear();
    requestRedraw();
  } else if (focused && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !bb.Contains(ImGui::GetIO().MousePos)) {
    form.timeSegment = -1;
    requestRedraw();
  } else if (focused && ImGui::GetActiveID() != 0 && ImGui::GetActiveID() != fid) {
    form.timeSegment = -1;  // another input took focus
  }
  if (form.timeSegment < 0) return;

  // Keyboard.
  const int seg = form.timeSegment;
  auto setDisplayHour = [&](int h12) { form.hour = (h12 % 12) + (form.hour >= 12 ? 12 : 0); };
  auto step = [&](int delta) {
    if (seg == 0) form.hour = (form.hour + delta + 24) % 24;
    if (seg == 1) form.minute = (form.minute + delta + 60) % 60;
    if (seg == 2) form.hour = (form.hour + 12) % 24;
    form.timeTyped.clear();
  };
  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) step(1);
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) step(-1);
  if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && seg > 0) form.timeSegment = seg - 1, form.timeTyped.clear();
  if ((ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_Tab)) && seg < 2)
    form.timeSegment = seg + 1, form.timeTyped.clear();
  ImGuiIO& io = ImGui::GetIO();
  for (int i = 0; i < io.InputQueueCharacters.Size; ++i) {
    const ImWchar c = io.InputQueueCharacters[i];
    const int s = form.timeSegment;
    if (s == 2) {
      if (c == 'a' || c == 'A') form.hour = form.hour % 12;
      if (c == 'p' || c == 'P') form.hour = form.hour % 12 + 12;
      continue;
    }
    if (c < '0' || c > '9') continue;
    form.timeTyped.push_back(static_cast<char>(c));
    const int v = std::stoi(form.timeTyped);
    if (s == 0) {
      if (form.timeTyped.size() == 1) {
        if (v > 0) setDisplayHour(v);
        if (v > 1) form.timeSegment = 1, form.timeTyped.clear();
      } else {
        setDisplayHour(std::clamp(v, 1, 12));
        form.timeSegment = 1;
        form.timeTyped.clear();
      }
    } else if (s == 1) {
      form.minute = std::clamp(v, 0, 59);
      if (form.timeTyped.size() == 2 || v > 5) form.timeSegment = 2, form.timeTyped.clear();
    }
  }
  if (io.InputQueueCharacters.Size > 0) requestRedraw();
}

float footerInnerWidth(float modalWidth) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  return std::min(modalWidth, std::min(vp->Size.x * 0.92f, vp->Size.x - 48.0f)) - 36.0f;
}

}  // namespace

void openCreateAlarm(AlarmForm& form) {
  form = AlarmForm{};
  form.open = true;
  form.focusName = true;
}

void openEditAlarm(AlarmForm& form, const Alarm& alarm) {
  form = AlarmForm{};
  form.open = true;
  form.editingId = alarm.id;
  form.name = alarm.name;
  form.hour = alarm.hour;
  form.minute = alarm.minute;
  form.repeat = alarm.repeat;
  form.daysOfWeek = alarm.daysOfWeek;
  form.enabled = alarm.enabled;
  form.focusName = true;
}

bool alarmFormModal(AlarmForm& form) {
  bool open = form.open;
  if (!form.open) {
    beginModal("", &open, ModalOptions{480.0f, "alarm-form"});
    return false;
  }
  const Tokens& t = tokens();
  const bool editing = !form.editingId.empty();
  bool deleteRequested = false, submitted = false, cancelled = false;
  if (beginModal(editing ? "Edit alarm" : "New alarm", &open, ModalOptions{480.0f, "alarm-form"})) {
    formLabel("Name");
    timers::focusOnAppear(&form.focusName);
    const bool enter = textInput("##alarm-name", &form.name,
                                 TextInputOptions{"e.g. Wake up", false, 0, false, 0, 12.5f, 550, ImGuiInputTextFlags_EnterReturnsTrue});
    gap(14);
    formLabel("Time");
    timeField(form);
    gap(14);
    formLabel("Repeat");
    {
      const float avail = ImGui::GetContentRegionAvail().x;
      const float bw = (avail - 6.0f) * 0.5f, bh = 12.5f * 1.5f + 16.0f + 2.0f;
      const ImVec2 start = ImGui::GetCursorScreenPos();
      if (pillButton("##once", "Once", start, ImVec2(bw, bh), form.repeat == AlarmRepeat::Once, PillStyle::Toggle))
        form.repeat = AlarmRepeat::Once;
      if (pillButton("##weekly", "Weekly", ImVec2(start.x + bw + 6.0f, start.y), ImVec2(bw, bh), form.repeat == AlarmRepeat::Weekly,
                     PillStyle::Toggle))
        form.repeat = AlarmRepeat::Weekly;
      ImGui::Dummy(ImVec2(avail, bh));
    }
    gap(14);
    formLabel(form.repeat == AlarmRepeat::Weekly ? "Repeats on" : "Day (optional — leave blank for the next occurrence)");
    {
      const float avail = ImGui::GetContentRegionAvail().x;
      const float bh = 11.5f * 1.5f + 14.0f + 2.0f;
      ImVec2 p = ImGui::GetCursorScreenPos();
      const float left = p.x;
      float rowsH = bh;
      for (int day = 0; day < 7; ++day) {
        if (p.x + 40.0f > left + avail + 0.5f) {  // flex-wrap
          p.x = left;
          p.y += bh + 6.0f;
          rowsH += bh + 6.0f;
        }
        const bool active = std::find(form.daysOfWeek.begin(), form.daysOfWeek.end(), day) != form.daysOfWeek.end();
        ImGui::PushID(day);
        if (pillButton("##day", kWeekdayLabels[static_cast<size_t>(day)], p, ImVec2(40.0f, bh), active, PillStyle::Day)) {
          if (active)
            form.daysOfWeek.erase(std::remove(form.daysOfWeek.begin(), form.daysOfWeek.end(), day), form.daysOfWeek.end());
          else {
            form.daysOfWeek.push_back(day);
            std::sort(form.daysOfWeek.begin(), form.daysOfWeek.end());
          }
        }
        ImGui::PopID();
        p.x += 40.0f + 6.0f;
      }
      ImGui::Dummy(ImVec2(avail, rowsH));
    }

    const bool canSubmit = !timers::trimmed(form.name).empty();
    if (enter && canSubmit) submitted = true;
    if (modalFooter()) {
      const char* saveLabel = editing ? "Save changes##alarm-form" : "Create alarm##alarm-form";
      if (editing) {
        const float startX = ImGui::GetCursorScreenPos().x;
        if (timers::coloredGhostButton("Delete##alarm-form", t.danger)) deleteRequested = true;
        const float delW = ImGui::GetItemRectMax().x - startX;
        const float rest = buttonSize("Cancel##alarm-form").x + 8.0f + buttonSize(saveLabel).x;
        ImGui::SameLine(0, std::max(8.0f, footerInnerWidth(480.0f) - delW - rest));
      }
      if (button("Cancel##alarm-form", ButtonOptions{ButtonVariant::Ghost})) cancelled = true;
      ImGui::SameLine(0, 8);
      if (button(saveLabel, ButtonOptions{ButtonVariant::Primary, std::nullopt, 15.0f, !canSubmit})) submitted = true;
    }
    endModal();
  }
  if (submitted) {
    const AlarmFormInput input{timers::trimmed(form.name), form.hour, form.minute, form.repeat, form.daysOfWeek,
                               editing ? form.enabled : true};
    if (editing)
      updateAlarm(form.editingId, input);
    else
      createAlarm(input);
    form.open = false;
  }
  if (cancelled || !open || deleteRequested) form.open = false;
  return deleteRequested;
}

void openCreateCountdown(CountdownForm& form) {
  form = CountdownForm{};
  form.open = true;
  form.focusName = true;
}

void countdownFormModal(CountdownForm& form) {
  bool open = form.open;
  if (!form.open) {
    beginModal("", &open, ModalOptions{480.0f, "countdown-form"});
    return;
  }
  const Tokens& t = tokens();
  auto num = [](const std::string& s) -> double {
    if (s.empty()) return 0;
    try {
      return std::stod(s);
    } catch (...) {
      return 0;
    }
  };
  const double totalMs = (num(form.hours) * 3600 + num(form.minutes) * 60 + num(form.seconds)) * 1000;
  const bool canSubmit = !timers::trimmed(form.name).empty() && totalMs > 0;
  bool submitted = false, cancelled = false;
  if (beginModal("New timer", &open, ModalOptions{480.0f, "countdown-form"})) {
    formLabel("Name");
    timers::focusOnAppear(&form.focusName);
    const bool enter = textInput("##cd-name", &form.name,
                                 TextInputOptions{"e.g. Pasta", false, 0, false, 0, 12.5f, 550, ImGuiInputTextFlags_EnterReturnsTrue});
    if (enter && canSubmit) submitted = true;
    gap(14);
    formLabel("Duration");
    {
      // .clock-form__duration-row: three equal columns, gap 10; input (16px / 650) over an 11px label.
      const float avail = ImGui::GetContentRegionAvail().x;
      const float colW = (avail - 20.0f) / 3.0f;
      const ImVec2 start = ImGui::GetCursorScreenPos();
      std::string* fields[3] = {&form.hours, &form.minutes, &form.seconds};
      const char* labels[3] = {"hours", "min", "sec"};
      const timers::NumberFieldStyle ns{colW, 16.0f, 650, 8.0f, t.radiusSm, 4};
      const float inputH = 16.0f * 1.2f + 16.0f + 2.0f;
      for (int i = 0; i < 3; ++i) {
        const float x = start.x + static_cast<float>(i) * (colW + 10.0f);
        ImGui::SetCursorScreenPos(ImVec2(x, start.y));
        ImGui::PushID(i);
        timers::numberField("##dur", fields[i], ns);
        ImGui::PopID();
        const float lw = textSize(labels[i], 11.0f, 550).x;
        drawText(ImGui::GetWindowDrawList(), ImVec2(std::round(x + (colW - lw) * 0.5f), start.y + inputH + 4.0f), labels[i],
                 TextStyle{11.0f, 550, detail::styleAlpha(t.textTertiary), 1.5f});
      }
      ImGui::SetCursorScreenPos(start);
      ImGui::Dummy(ImVec2(avail, inputH + 4.0f + 11.0f * 1.5f));
    }
    if (modalFooter()) {
      if (button("Cancel##cd-form", ButtonOptions{ButtonVariant::Ghost})) cancelled = true;
      ImGui::SameLine(0, 8);
      if (button("Create timer##cd-form", ButtonOptions{ButtonVariant::Primary, std::nullopt, 15.0f, !canSubmit})) submitted = true;
    }
    endModal();
  }
  if (submitted && canSubmit) {
    createCountdownTimer(CountdownTimerFormInput{timers::trimmed(form.name), static_cast<int64_t>(totalMs)});
    form.open = false;
  }
  if (cancelled || !open) form.open = false;
}

}  // namespace shiba::ui::clock
