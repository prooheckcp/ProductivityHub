#include "event_form_modal.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "calendar_widgets.hpp"
#include "form_controls.hpp"
#include "shiba/core/logic/calendar_grid.hpp"
#include "shiba/core/logic/calendar_recurrence.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "shiba/ui/widgets/modal.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;

constexpr TimeMs kDefaultDurationMs = 60LL * 60 * 1000;

struct ReminderPreset {
  int minutes;
  const char* label;
};
constexpr ReminderPreset kReminderPresets[] = {{0, "At start"}, {5, "5 min"},   {10, "10 min"},
                                               {30, "30 min"},  {60, "1 hour"}, {1440, "1 day"}};

const std::vector<std::string>& freqLabels() {
  static const std::vector<std::string> labels = {"Does not repeat", "Daily", "Weekly", "Monthly", "Yearly"};
  return labels;
}

// ---- <input type="date"|"time"> conversion. Both are local-time strings, so
// everything goes through local date parts. ----

std::string toDateInput(TimeMs ms) {
  const core::LocalTime d = core::toLocal(ms);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", d.year, d.month + 1, d.day);
  return buf;
}

std::string toTimeInput(TimeMs ms) {
  const core::LocalTime d = core::toLocal(ms);
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02d:%02d", d.hour, d.minute);
  return buf;
}

// NaN-like failure is reported through `ok`.
TimeMs fromInputs(const std::string& dateValue, const std::string& timeValue, bool* ok) {
  int y = 0, mo = 0, d = 0, h = 0, mi = 0;
  if (std::sscanf(dateValue.c_str(), "%d-%d-%d", &y, &mo, &d) != 3) {
    *ok = false;
    return 0;
  }
  std::sscanf((timeValue.empty() ? std::string("00:00") : timeValue).c_str(), "%d:%d", &h, &mi);
  return core::fromLocal(y, (mo ? mo : 1) - 1, d ? d : 1, h, mi);
}

std::string lowerAscii(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

std::string trim(const std::string& s) {
  const size_t b = s.find_first_not_of(" \t\n\r");
  if (b == std::string::npos) return "";
  return s.substr(b, s.find_last_not_of(" \t\n\r") - b + 1);
}

// .event-form__toggle and friends.
BoxStyle toggleStyle(bool active, float width) {
  const Tokens& t = tokens();
  BoxStyle s;
  s.padding = ImVec2(10, 7);
  s.radius = t.radiusMd;
  s.fontSize = 12.5f;
  s.weight = 600;
  s.width = width;
  // Selected: accent-soft with an accent hairline; resting: neutral fill.
  s.border = active ? mix(t.accentText, t.inputBorder, 0.45f) : t.hairline;
  s.bg = active ? t.accentSoft : t.fillSubtle;
  s.bgHover = active ? t.accentSoftHover : t.fillPressed;
  s.text = active ? t.accentText : t.textSecondary;
  s.textHover = active ? t.accentText : t.textPrimary;
  return s;
}

void hint(const std::string& s) { text(s, TextStyle{11.5f, 450, tokens().textTertiary, 1.45f, true}); }

// .form-field label (no trailing gap: callers add it).
void fieldLabelAt(ImVec2 p, const char* label) {
  drawText(ImGui::GetWindowDrawList(), p, label, TextStyle{12.5f, 550, tokens().textSecondary, 1.5f});
}

constexpr float kLabelH = 12.5f * 1.5f;

// Sets the window's content width for widgets that size themselves from the
// available width (textInput without an explicit width, etc.).
struct ContentWidth {
  ImGuiWindow* w;
  float saved;
  ContentWidth(float x, float width) : w(ImGui::GetCurrentWindow()), saved(w->ContentRegionRect.Max.x) {
    w->ContentRegionRect.Max.x = x + width;
    w->WorkRect.Max.x = x + width;
  }
  ~ContentWidth() {
    w->ContentRegionRect.Max.x = saved;
    w->WorkRect.Max.x = saved;
  }
};

}  // namespace

void EventFormModal::open(const CalendarEvent* event, TimeMs initialStartMs, bool initialAllDay,
                          const std::vector<CalendarCollection>& calendars) {
  open_ = true;
  ++generation_;
  editing_ = event != nullptr;
  const TimeMs startMs = event ? event->startMs : initialStartMs;
  const TimeMs endMs = event ? event->endMs : initialStartMs + kDefaultDurationMs;
  const bool allDayInitial = event ? event->allDay : initialAllDay;
  title_ = event ? event->title : "";
  calendarId_ = event ? event->calendarId : (calendars.empty() ? Id() : calendars.front().id);
  allDay_ = allDayInitial;
  startDate_ = toDateInput(startMs);
  startTime_ = toTimeInput(startMs);
  // All-day ranges are stored with an exclusive end but shown inclusively — the
  // user picked "through Friday", not "up to Saturday morning".
  endDate_ = toDateInput(allDayInitial ? cg::addDays(endMs, -1) : endMs);
  endTime_ = toTimeInput(endMs);
  location_ = event ? event->location : "";
  description_ = event ? event->description : "";
  color_ = event ? event->color : std::nullopt;
  reminders_ = event ? event->reminderMinutes : std::vector<int>{};
  taskIds_ = event ? event->taskIds : std::vector<Id>{};
  taskQuery_.clear();
  recurrence_ = event ? event->recurrence : std::nullopt;
  recurrenceEnd_ = RecurrenceEnd::Never;
  if (recurrence_) {
    if (recurrence_->count > 0)
      recurrenceEnd_ = RecurrenceEnd::Count;
    else if (recurrence_->untilMs)
      recurrenceEnd_ = RecurrenceEnd::Until;
  }
  // A Google event that already exists upstream can't change calendars: moving
  // between calendars is a different API operation (move, not patch) and doing
  // it as a patch would silently strand the original.
  googleLocked_ = event != nullptr && event->googleEventId.has_value();
  validationError_.reset();
  focusTitle_ = true;
}

void EventFormModal::debugSeedRecurrence() {
  recurrence_ = core::emptyCalendarRecurrence(CalendarRecurrenceFreq::Weekly);
  recurrence_->daysOfWeek = {1, 3};
  recurrence_->count = 10;
  recurrenceEnd_ = RecurrenceEnd::Count;
  reminders_ = {10};
}

std::variant<std::string, CalendarEventFormInput> EventFormModal::buildInput() const {
  if (calendarId_.empty()) return std::string("Pick a calendar for this event.");
  bool ok = true;
  const TimeMs resolvedStart =
      allDay_ ? cg::startOfDay(fromInputs(startDate_, "00:00", &ok)) : fromInputs(startDate_, startTime_, &ok);
  // Inclusive end date in the form, exclusive midnight in storage.
  const TimeMs resolvedEnd =
      allDay_ ? cg::addDays(cg::startOfDay(fromInputs(endDate_, "00:00", &ok)), 1) : fromInputs(endDate_, endTime_, &ok);
  if (!ok) return std::string("Enter a valid date and time.");
  if (resolvedEnd <= resolvedStart) return std::string("The end must come after the start.");

  std::optional<CalendarRecurrence> resolvedRecurrence;
  if (recurrence_) {
    CalendarRecurrence r = *recurrence_;
    r.interval = std::max(1, r.interval ? r.interval : 1);
    r.count = recurrenceEnd_ == RecurrenceEnd::Count ? std::max(1, r.count ? r.count : 1) : 0;
    r.untilMs = recurrenceEnd_ == RecurrenceEnd::Until ? recurrence_->untilMs : std::nullopt;
    if (recurrenceEnd_ == RecurrenceEnd::Until && !r.untilMs) return std::string("Pick the date the repeat should end on.");
    resolvedRecurrence = r;
  }

  CalendarEventFormInput input;
  input.calendarId = calendarId_;
  input.title = title_;
  input.description = description_;
  input.location = location_;
  input.allDay = allDay_;
  input.startMs = resolvedStart;
  input.endMs = resolvedEnd;
  input.recurrence = resolvedRecurrence;
  input.reminderMinutes = reminders_;
  input.color = color_;
  input.taskIds = taskIds_;
  return input;
}

void EventFormModal::draw(const std::vector<CalendarCollection>& calendars, const std::vector<Task>& tasks,
                          const Callbacks& cb) {
  const Tokens& t = tokens();
  // Called every frame even when closed: beginModal() with a false flag is what
  // closes the ImGui popup after the form asked to close.
  ImGui::PushID(generation_);
  bool openFlag = open_;
  ModalOptions mo;
  mo.width = 540.0f;
  mo.id = "calendar-event-form";
  if (!beginModal(editing_ ? "Edit event" : "New event", &openFlag, mo)) {
    open_ = openFlag;
    ImGui::PopID();
    return;
  }
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  ImDrawList* dl = w->DrawList;
  const float W = ImGui::GetContentRegionAvail().x;
  const float x0 = w->DC.CursorPos.x;

  const CalendarCollection* selectedCalendar = nullptr;
  for (const auto& c : calendars)
    if (c.id == calendarId_) selectedCalendar = &c;
  const ImU32 effectiveColor =
      paletteColor(color_ ? color_ : (selectedCalendar ? std::optional<std::string>(selectedCalendar->color) : std::nullopt));

  // ---- Title ----
  formLabel("Title");
  if (focusTitle_) {
    ImGui::SetKeyboardFocusHere();
    focusTitle_ = false;
  }
  textInput("##title", &title_, TextInputOptions{"Add a title"});
  gap(14);

  // ---- Calendar + Colour (align-items: flex-end) ----
  {
    const ImVec2 p = w->DC.CursorPos;
    constexpr float kSw = 18.0f;
    const float colourW = std::min(200.0f, W * 0.5f);
    const int perRow = std::max(1, static_cast<int>((colourW + 4.0f) / (kSw + 4.0f)));
    const int swatchCount = 1 + static_cast<int>(core::calendarColors().size());
    const int rows = (swatchCount + perRow - 1) / perRow;
    const float colourH = kLabelH + 6.0f + static_cast<float>(rows) * kSw + static_cast<float>(rows - 1) * 4.0f;
    const float calH = kLabelH + 6.0f + kFieldHeight;
    const float rowH = std::max(colourH, calH);
    const float calW = W - 12.0f - colourW;
    // Calendar
    fieldLabelAt(ImVec2(p.x, p.y + rowH - calH), "Calendar");
    std::vector<std::string> names;
    int current = -1;
    for (size_t i = 0; i < calendars.size(); ++i) {
      names.push_back(calendars[i].name + (calendars[i].source == CalendarSource::Google ? " (Google)" : ""));
      if (calendars[i].id == calendarId_) current = static_cast<int>(i);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH - kFieldHeight));
    if (formSelect("##calendar", &current, names, calW, googleLocked_) && current >= 0)
      calendarId_ = calendars[static_cast<size_t>(current)].id;
    // Colour
    const float cx = p.x + calW + 12.0f;
    const float cy = p.y + rowH - colourH;
    fieldLabelAt(ImVec2(cx, cy), "Colour");
    const auto& palette = core::calendarColors();
    for (int i = 0; i < swatchCount; ++i) {
      const ImVec2 mn(cx + static_cast<float>(i % perRow) * (kSw + 4.0f),
                      cy + kLabelH + 6.0f + static_cast<float>(i / perRow) * (kSw + 4.0f));
      const ImRect r(mn, ImVec2(mn.x + kSw, mn.y + kSw));
      ImGui::PushID(i);
      const Hit h = hitRect("##colour", r);
      ImGui::PopID();
      ImU32 col;
      bool active;
      const char* tip;
      if (i == 0) {
        col = paletteColor(selectedCalendar ? std::optional<std::string>(selectedCalendar->color) : std::nullopt);
        active = !color_.has_value();
        tip = "Use the calendar's colour";
      } else {
        const auto& c = palette[static_cast<size_t>(i - 1)];
        col = hex(c.hex);
        active = color_ && *color_ == c.key;
        tip = c.label;
      }
      drawSwatch(dl, mn, kSw, col, active);
      if (h.hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        tooltip(tip);
      }
      if (h.pressed) {
        if (i == 0)
          color_.reset();
        else
          color_ = std::string(palette[static_cast<size_t>(i - 1)].key);
      }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(W, rowH));
  }
  gap(14);

  if (googleLocked_) {
    hint("This event lives on a Google calendar. Moving it to a different calendar isn’t supported yet — delete it "
         "and create a new one instead.");
    gap(14);
  }

  // ---- Timed / All day ----
  {
    const float bw = (W - 6.0f) / 2.0f;
    if (boxButton("##timed", "Timed", toggleStyle(!allDay_, bw))) allDay_ = false;
    ImGui::SameLine(0, 6);
    if (boxButton("##allday", "All day", toggleStyle(allDay_, bw))) allDay_ = true;
  }
  gap(14);

  // ---- Starts / Ends ----
  {
    const ImVec2 p = w->DC.CursorPos;
    const float colW = (W - 12.0f) / 2.0f;
    auto dateTime = [&](float x, const char* label, const char* id, std::string* date, std::string* time) {
      fieldLabelAt(ImVec2(x, p.y), label);
      ImGui::SetCursorScreenPos(ImVec2(x, p.y + kLabelH + 6.0f));
      ImGui::PushID(id);
      if (allDay_) {
        dateField("##date", date, colW);
      } else {
        const float fw = (colW - 6.0f) / 2.0f;
        dateField("##date", date, fw);
        ImGui::SetCursorScreenPos(ImVec2(x + fw + 6.0f, p.y + kLabelH + 6.0f));
        ContentWidth cwScope(x + fw + 6.0f, fw);
        timeField("##time", time, fw);
      }
      ImGui::PopID();
    };
    dateTime(p.x, "Starts", "start", &startDate_, &startTime_);
    dateTime(p.x + colW + 12.0f, "Ends", "end", &endDate_, &endTime_);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(W, kLabelH + 6.0f + kFieldHeight));
  }
  gap(14);

  // ---- Repeats ----
  formLabel("Repeats");
  {
    int freq = 0;
    if (recurrence_) freq = 1 + static_cast<int>(recurrence_->freq);
    if (formSelect("##freq", &freq, freqLabels(), W)) {
      if (freq == 0) {
        recurrence_.reset();
        recurrenceEnd_ = RecurrenceEnd::Never;
      } else {
        const auto value = static_cast<CalendarRecurrenceFreq>(freq - 1);
        if (!recurrence_) recurrence_ = core::emptyCalendarRecurrence(value);
        recurrence_->freq = value;
      }
    }
  }

  // ---- Recurrence details ----
  if (recurrence_) {
    gap(14);
    const ImVec2 p = w->DC.CursorPos;
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    const float innerX = p.x + 13.0f;
    const float innerW = W - 26.0f;
    ImGui::SetCursorScreenPos(ImVec2(innerX, p.y + 13.0f));
    ImGui::BeginGroup();
    {
      ContentWidth cwScope(innerX, innerW);
      formLabel("Every");
      numberField("##interval", &recurrence_->interval, 72.0f);
      const ImRect nr(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
      const bool one = recurrence_->interval == 1;
      const char* unit = "";
      switch (recurrence_->freq) {
        case CalendarRecurrenceFreq::Daily: unit = one ? "day" : "days"; break;
        case CalendarRecurrenceFreq::Weekly: unit = one ? "week" : "weeks"; break;
        case CalendarRecurrenceFreq::Monthly: unit = one ? "month" : "months"; break;
        case CalendarRecurrenceFreq::Yearly: unit = one ? "year" : "years"; break;
      }
      drawText(dl, ImVec2(nr.Max.x + 8.0f, nr.GetCenter().y - 12.5f * 0.75f), unit,
               TextStyle{12.5f, 400, t.textSecondary, 1.5f});

      if (recurrence_->freq == CalendarRecurrenceFreq::Weekly) {
        gap(12);
        formLabel("On");
        for (int day = 0; day < 7; ++day) {
          const bool active =
              std::find(recurrence_->daysOfWeek.begin(), recurrence_->daysOfWeek.end(), day) != recurrence_->daysOfWeek.end();
          BoxStyle s;
          s.padding = ImVec2(0, 6);
          s.width = 38.0f;
          s.radius = t.radiusSm;
          s.fontSize = 11.5f;
          s.weight = 600;
          s.border = active ? 0 : t.hairline;
          s.bg = t.fillSubtle;
          s.bgHover = t.fillPressed;
          s.text = active ? t.accentContrast : t.textSecondary;
          s.gradient = active;
          s.height = 11.5f * 1.5f + 12.0f + 2.0f;
          if (day > 0) ImGui::SameLine(0, 5);
          ImGui::PushID(day);
          const std::string label = std::string(cg::kWeekdayLabels[static_cast<size_t>(day)]).substr(0, 2);
          if (boxButton("##day", label, s)) {
            auto& days = recurrence_->daysOfWeek;
            if (active)
              days.erase(std::remove(days.begin(), days.end(), day), days.end());
            else
              days.push_back(day);
          }
          ImGui::PopID();
        }
        gap(6);
        hint("Leave all off to repeat on the event’s own weekday.");
      }

      gap(12);
      formLabel("Ends");
      const float tw = (innerW - 12.0f) / 3.0f;
      const RecurrenceEnd opts[] = {RecurrenceEnd::Never, RecurrenceEnd::Count, RecurrenceEnd::Until};
      const char* labels[] = {"Never", "After N", "On date"};
      for (int i = 0; i < 3; ++i) {
        if (i > 0) ImGui::SameLine(0, 6);
        ImGui::PushID(i);
        if (boxButton("##end", labels[i], toggleStyle(recurrenceEnd_ == opts[i], tw))) recurrenceEnd_ = opts[i];
        ImGui::PopID();
      }
      if (recurrenceEnd_ == RecurrenceEnd::Count) {
        gap(6);
        if (recurrence_->count == 0) recurrence_->count = 1;  // value={count || 1}
        numberField("##count", &recurrence_->count, 72.0f);
        const ImRect nr(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        drawText(dl, ImVec2(nr.Max.x + 8.0f, nr.GetCenter().y - 12.5f * 0.75f), "occurrences",
                 TextStyle{12.5f, 400, t.textSecondary, 1.5f});
      }
      if (recurrenceEnd_ == RecurrenceEnd::Until) {
        gap(6);
        std::string until = recurrence_->untilMs ? toDateInput(*recurrence_->untilMs) : "";
        if (dateField("##until", &until, std::min(200.0f, innerW))) {
          bool ok = true;
          const TimeMs day = fromInputs(until, "00:00", &ok);
          // End of the chosen day, so an event on that date still counts.
          if (ok) recurrence_->untilMs = cg::addDays(cg::startOfDay(day), 1) - 1;
        }
      }
    }
    ImGui::EndGroup();
    const float bottom = ImGui::GetItemRectMax().y + 13.0f;
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(p, ImVec2(p.x + W, bottom), t.fillSubtle, t.radiusMd);
    dl->AddRect(p, ImVec2(p.x + W, bottom), t.hairline, t.radiusMd, 1.0f);
    split.Merge(dl);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(W, bottom - p.y));
  }
  gap(14);

  // ---- Notify me ----
  formLabel("Notify me");
  {
    float x = x0;
    const float y = w->DC.CursorPos.y;
    float rowY = y;
    const float pillH = 11.5f * 1.5f + 10.0f + 2.0f;
    for (const ReminderPreset& preset : kReminderPresets) {
      const bool active = std::find(reminders_.begin(), reminders_.end(), preset.minutes) != reminders_.end();
      BoxStyle s;
      s.padding = ImVec2(11, 5);
      s.radius = 999.0f;
      s.fontSize = 11.5f;
      s.weight = 600;
      s.border = active ? mix(t.accentText, t.inputBorder, 0.45f) : t.hairline;
      s.bg = active ? t.accentSoft : t.fillSubtle;
      s.bgHover = active ? t.accentSoftHover : t.fillPressed;
      s.text = active ? t.accentText : t.textSecondary;
      s.textHover = active ? t.accentText : t.textPrimary;
      const ImVec2 sz = boxSize(preset.label, s);
      if (x > x0 && x + sz.x > x0 + W) {
        x = x0;
        rowY += pillH + 5.0f;
      }
      ImGui::SetCursorScreenPos(ImVec2(x, rowY));
      ImGui::PushID(preset.minutes);
      if (boxButton("##reminder", preset.label, s)) {
        if (active)
          reminders_.erase(std::remove(reminders_.begin(), reminders_.end(), preset.minutes), reminders_.end());
        else
          reminders_.push_back(preset.minutes);
      }
      ImGui::PopID();
      x += sz.x + 5.0f;
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, rowY + pillH));
    if (reminders_.empty()) {
      gap(6);
      hint("No notification for this event.");
    }
  }
  gap(14);

  // ---- Linked tasks ----
  formLabel("Linked tasks");
  {
    // Preserve the stored order, and skip ids whose task has since been deleted.
    std::vector<const Task*> linked;
    for (const Id& id : taskIds_)
      for (const Task& task : tasks)
        if (task.id == id) linked.push_back(&task);
    if (!linked.empty()) {
      for (size_t i = 0; i < linked.size(); ++i) {
        const Task& task = *linked[i];
        if (i > 0) gap(3);
        const ImVec2 p = w->DC.CursorPos;
        const float h = 12.0f * 1.5f + 8.0f + 2.0f;
        const ImRect li(p, ImVec2(p.x + W, p.y + h));
        dl->AddRectFilled(li.Min, li.Max, t.fillSubtle, t.radiusSm);
        ImGui::PushID(task.id.c_str());
        const ImRect removeR(ImVec2(li.Max.x - 7.0f - 18.0f, li.GetCenter().y - 9.0f), ImVec2(li.Max.x - 7.0f, li.GetCenter().y + 9.0f));
        const ImRect nameR(ImVec2(p.x + 7.0f, p.y + 5.0f), ImVec2(removeR.Min.x - 6.0f, li.Max.y - 5.0f));
        const Hit nh = hitRect("##open", nameR);
        const bool done = task.status == TaskStatus::Finished;
        ImU32 col = done ? t.textTertiary : (nh.hovered ? t.accentText : t.textPrimary);
        float tx = nameR.Min.x;
        if (done) {
          drawIcon(dl, IconId::Check, ImVec2(tx, nameR.GetCenter().y - 5.5f), 11.0f, col);
          tx += 11.0f + 5.0f;
        }
        const std::string name = ellipsize(task.name, nameR.Max.x - tx, 12.0f, 550);
        const float nw = drawText(dl, ImVec2(tx, nameR.Min.y), name, TextStyle{12.0f, 550, col, 1.5f});
        if (done || nh.hovered) {
          const float ly = std::round(nameR.Min.y + (done ? 9.5f : 16.0f));
          dl->AddLine(ImVec2(tx, ly), ImVec2(tx + nw, ly), col, 1.0f);
        }
        if (nh.hovered) {
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          tooltip("Open in To-Do");
        }
        if (nh.pressed && cb.onOpenTask) cb.onOpenTask(task.id);
        const Hit rh = hitRect("##unlink", removeR);
        if (rh.hovered) {
          dl->AddCircleFilled(removeR.GetCenter(), 9.0f, t.dangerSoft, 20);
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        const float xw = textWidth("×", 15.0f, 400);
        drawText(dl, ImVec2(removeR.GetCenter().x - xw * 0.5f, removeR.GetCenter().y - 7.5f), "×",
                 TextStyle{15.0f, 400, rh.hovered ? t.danger : t.textTertiary, 1.0f});
        const Id removeId = task.id;
        ImGui::PopID();
        ImGui::Dummy(ImVec2(W, h));
        if (rh.pressed) {
          taskIds_.erase(std::remove(taskIds_.begin(), taskIds_.end(), removeId), taskIds_.end());
          break;
        }
      }
      gap(6);
    }
    textInput("##task-search", &taskQuery_, TextInputOptions{"Search tasks to link…"});
    const std::string query = lowerAscii(trim(taskQuery_));
    if (!query.empty()) {
      std::vector<const Task*> matches;
      for (const Task& task : tasks) {
        if (matches.size() >= 6) break;
        if (std::find(taskIds_.begin(), taskIds_.end(), task.id) != taskIds_.end()) continue;
        if (lowerAscii(task.name).find(query) != std::string::npos) matches.push_back(&task);
      }
      gap(6 + 4);
      const ImVec2 p = w->DC.CursorPos;
      const float itemH = 12.0f * 1.5f + 10.0f;
      const float listH = 8.0f + 2.0f + (matches.empty() ? 11.5f * 1.5f + 10.0f
                                                         : static_cast<float>(matches.size()) * itemH +
                                                               static_cast<float>(matches.size() - 1) * 3.0f);
      const ImRect box(p, ImVec2(p.x + W, p.y + listH));
      // An inline popover inside the modal's glass: near-opaque raised tint (no nested blur).
      drawGlassShadow(dl, box.Min, box.Max, t.radiusMd);
      dl->AddRectFilled(box.Min, box.Max, t.glassTintRaised, t.radiusMd);
      drawInnerHighlight(dl, box.Min, box.Max, t.radiusMd, t.glassHighlight);
      dl->AddRect(box.Min, box.Max, t.glassBorder, t.radiusMd, 1.0f);
      if (matches.empty()) {
        drawText(dl, ImVec2(p.x + 5.0f + 7.0f, p.y + 5.0f + 5.0f), "No matching tasks",
                 TextStyle{11.5f, 400, t.textTertiary, 1.5f});
      }
      float y = p.y + 5.0f;
      std::optional<Id> add;
      for (const Task* task : matches) {
        const ImRect r(ImVec2(p.x + 5.0f, y), ImVec2(p.x + W - 5.0f, y + itemH));
        ImGui::PushID(task->id.c_str());
        const Hit h = hitRect("##result", r);
        ImGui::PopID();
        if (h.hovered) {
          dl->AddRectFilled(r.Min, r.Max, withAlpha(t.fillHover, 1.4f), t.radiusSm);
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        drawText(dl, ImVec2(r.Min.x + 7.0f, r.Min.y + 5.0f), ellipsize(task->name, r.GetWidth() - 14.0f, 12.0f, 550),
                 TextStyle{12.0f, 550, t.textPrimary, 1.5f});
        if (h.pressed) add = task->id;
        y += itemH + 3.0f;
      }
      ImGui::Dummy(ImVec2(W, listH));
      if (add) {
        taskIds_.push_back(*add);
        taskQuery_.clear();
      }
    }
    if (linked.empty() && query.empty()) {
      gap(6);
      hint("Attach the to-do items this event is for.");
    }
  }
  gap(14);

  // ---- Location / Description ----
  formLabel("Location");
  textInput("##location", &location_, TextInputOptions{"Add a place"});
  gap(14);
  formLabel("Description");
  {
    TextInputOptions o{"Add details"};
    o.multiline = true;
    textInput("##description", &description_, o);
  }
  gap(14);

  // ---- Preview ----
  {
    const ImVec2 p = w->DC.CursorPos;
    const float h = 12.5f * 1.5f + 16.0f;
    // The block chip look: a soft wash of the colour with a solid leading bar.
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), setAlpha(effectiveColor, t.dark ? 0.24f : 0.15f), t.radiusSm);
    dl->PushClipRect(p, ImVec2(p.x + 3.0f, p.y + h), true);
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), effectiveColor, t.radiusSm, ImDrawFlags_RoundLeft);
    dl->PopClipRect();
    dl->AddCircleFilled(ImVec2(p.x + 3.0f + 10.0f + 4.0f, p.y + h * 0.5f), 4.0f, effectiveColor, 16);
    const std::string shown = trim(title_).empty() ? std::string("Untitled event") : trim(title_);
    drawText(dl, ImVec2(p.x + 3.0f + 10.0f + 8.0f + 8.0f, p.y + 8.0f), ellipsize(shown, W - 40.0f, 12.5f, 600),
             TextStyle{12.5f, 600, t.textPrimary, 1.5f});
    ImGui::Dummy(ImVec2(W, h));
  }

  if (validationError_) {
    gap(14);
    text(*validationError_, TextStyle{12.0f, 550, t.danger, 1.5f, true});
  }

  // ---- Footer: Delete on the left, Cancel / Save on the right ----
  bool submit = false;
  if (modalFooter()) {
    const float left = ImGui::GetItemRectMin().x + 18.0f;
    const float right = ImGui::GetItemRectMax().x - 18.0f;
    const float y = ImGui::GetCursorScreenPos().y;
    if (cb.onDelete) {
      ImGui::SetCursorScreenPos(ImVec2(left, y));
      if (button("Delete##event-form", ButtonOptions{ButtonVariant::Danger})) {
        cb.onDelete();
        openFlag = false;
      }
    }
    const float rightW = buttonSize("Cancel", ButtonOptions{ButtonVariant::Ghost}).x + 8.0f +
                         buttonSize("Save", ButtonOptions{ButtonVariant::Primary}).x;
    ImGui::SetCursorScreenPos(ImVec2(right - rightW, y));
    if (button("Cancel##event-form", ButtonOptions{ButtonVariant::Ghost})) openFlag = false;
    ImGui::SameLine(0, 8);
    if (button("Save##event-form", ButtonOptions{ButtonVariant::Primary})) submit = true;
  }
  if (submit) {
    auto built = buildInput();
    if (auto* err = std::get_if<std::string>(&built)) {
      validationError_ = *err;
    } else {
      validationError_.reset();
      const auto error = cb.onSubmit ? cb.onSubmit(std::get<CalendarEventFormInput>(built)) : std::nullopt;
      if (error)
        validationError_ = *error;
      else
        openFlag = false;
    }
    requestRedraw();
  }
  endModal();
  open_ = openFlag;
  ImGui::PopID();
}

}  // namespace shiba::ui::calendar
