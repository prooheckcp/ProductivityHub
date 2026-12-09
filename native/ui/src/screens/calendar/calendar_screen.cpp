// Port of pages/Calendar.tsx + Calendar.css: the calendar page (routes
// /calendar and /calendar/:view).
//
// Debug hooks for screenshots, SHIBA_DEBUG_STATE (comma-separated):
//   calendar.anchor=YYYY-MM-DD   start on that date instead of today
//   calendar.form                open the New event form
//   calendar.edit                open the Edit form for the first editable event in view
//   calendar.recurrence          New event form with a weekly repeat filled in
//   calendar.google              open the Google Calendar modal
//   calendar.reminder            show a sample reminder toast
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "calendar_format.hpp"
#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "../../widgets/util.hpp"
#include "event_drag.hpp"
#include "event_form_modal.hpp"
#include "google_calendar_modal.hpp"
#include "shiba/core/logic/calendar_recurrence.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "use_calendar.hpp"

namespace shiba::ui::calendar {

void showSampleReminderToast();  // event_reminder_toast.cpp

namespace {

namespace cg = core::calgrid;

constexpr int kAgendaDays = 30;
// Default hour for an event created by clicking a month cell, which carries a
// day but no time of its own.

const char* viewSlug(CalendarViewMode v) {
  switch (v) {
    case CalendarViewMode::Month: return "month";
    case CalendarViewMode::Week: return "week";
    case CalendarViewMode::Day: return "day";
    case CalendarViewMode::Agenda: return "agenda";
  }
  return "month";
}

// VIEW_LABELS
const char* viewLabel(CalendarViewMode v) {
  switch (v) {
    case CalendarViewMode::Month: return "Month";
    case CalendarViewMode::Week: return "Week";
    case CalendarViewMode::Day: return "Day";
    case CalendarViewMode::Agenda: return "Schedule";
  }
  return "Month";
}

CalendarViewMode parseView(const Route& route) {
  const auto it = route.params.find("view");
  if (it != route.params.end())
    for (CalendarViewMode v : cg::kCalendarViews)
      if (it->second == viewSlug(v)) return v;
  return CalendarViewMode::Month;
}

// A new event's default start when the user hits "New event" rather than
// clicking a slot: the next half hour, so it isn't dated in the past.
TimeMs nextHalfHour() {
  const TimeMs slot = 30 * 60'000;
  return (core::nowMs() + slot - 1) / slot * slot;
}

struct ItemsKey {
  uint64_t version = 0;
  CalendarViewMode view = CalendarViewMode::Month;
  TimeMs start = 0, end = 0;
  bool alarms = false, tasks = false;
  bool operator==(const ItemsKey&) const = default;
};

struct DaysKey {
  uint64_t items = 0;
  uint64_t preview = 0;
  bool operator==(const DaysKey&) const = default;
};

struct PageState {
  bool initialised = false;
  TimeMs anchorMs = 0;
  // localStorage 'calendarShowAlarms' / 'calendarShowTasks' (in memory here).
  bool showAlarms = true;
  bool showTasks = true;
  EventDrag drag;
  EventFormModal form;
  GoogleCalendarModal google;
  std::optional<CalendarEvent> deleting;
  bool deletingOpen = false;
  std::optional<CalendarCollection> deletingCalendar;
  bool deletingCalendarOpen = false;
  std::optional<Id> editingId;

  // Caches: rebuilt only when their key changes.
  std::optional<ItemsKey> itemsKey;
  uint64_t itemsGen = 0;
  std::vector<CalendarItem> items;
  std::optional<DaysKey> daysKey;
  std::vector<DayData> days;

  std::optional<CalendarViewMode> lastView;
  int lastFrame = -10;
  std::vector<std::string> debug;
};

PageState& state() {
  static PageState s;
  return s;
}

std::vector<std::string> debugTokens() {
  std::vector<std::string> out;
  const char* env = std::getenv("SHIBA_DEBUG_STATE");
  if (!env) return out;
  std::stringstream ss(env);
  std::string tok;
  while (std::getline(ss, tok, ','))
    if (tok.rfind("calendar.", 0) == 0) out.push_back(tok);
  return out;
}

void openTask(const Id& taskId) {
  CalendarModel& m = CalendarModel::get();
  std::optional<Id> projectId;
  for (const Task& task : m.tasks()) {
    if (task.id != taskId) continue;
    for (const Category& c : m.categories())
      if (c.id == task.categoryId) projectId = c.projectId;
  }
  navigate(projectId ? "/todo/" + *projectId : "/todo");
}

void handleCreateAt(TimeMs startMs, bool allDay) {
  PageState& s = state();
  CalendarModel& m = CalendarModel::get();
  if (m.writableCalendars().empty()) return;
  if (s.drag.shouldSuppressClick()) return;
  s.editingId.reset();
  s.form.open(nullptr, startMs, allDay, m.writableCalendars());
}

void handleSelectItem(const CalendarItem& item) {
  PageState& s = state();
  CalendarModel& m = CalendarModel::get();
  // The click that ends a drag must not also open what was just dropped.
  if (s.drag.shouldSuppressClick()) return;
  // Alarms and task deadlines are owned by other pages — clicking one goes
  // there rather than opening an event form that couldn't save anything.
  if (item.source == cg::CalendarItemSource::Alarm) {
    navigate("/clock/alarms");
    return;
  }
  if (item.source == cg::CalendarItemSource::Task) {
    if (item.taskId) openTask(*item.taskId);
    return;
  }
  if (!item.eventId) return;
  const CalendarEvent* event = m.findEvent(*item.eventId);
  if (!event || item.readOnly) return;
  s.editingId = event->id;
  s.form.open(event, event->startMs, event->allDay, m.writableCalendars());
}

// .calendar-page__google: setup button next to New Event.
void googleButton() {
  const Tokens& t = tokens();
  CalendarModel& m = CalendarModel::get();
  const auto& g = m.google();
  const bool connected = g && g->status == GoogleCalendarStatus::Connected;
  const bool syncing = g && g->syncingSince.has_value();
  // Short label: the full account address goes in the tooltip.
  const char* label = syncing                                                     ? "Syncing…"
                      : (g && g->status == GoogleCalendarStatus::Connecting)      ? "Connecting…"
                      : connected                                                 ? "Google"
                                                                                  : "Connect Google";
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  const float tw = textWidth(label, 12.5f, 600);
  const ImVec2 size(1 + 12 + 15 + 7 + tw + 7 + 7 + 12 + 1, 12.5f * 1.5f + 14 + 2);
  const ImVec2 p = w->DC.CursorPos;
  const ImRect bb(p, ImVec2(p.x + size.x, p.y + size.y));
  ImGui::ItemSize(bb);
  const ImGuiID id = w->GetID("##google-button");
  if (!ImGui::ItemAdd(bb, id)) return;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  ImDrawList* dl = w->DrawList;
  // Secondary button look (it sits on the wallpaper next to New Event).
  const detail::Interaction ia = detail::interaction(id, hovered, held);
  dl->AddRectFilled(bb.Min, bb.Max, detail::lerpColor(t.controlBg, t.controlBgHover, ia.hover), t.radiusMd);
  if (ia.press > 0.01f) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, ia.press), t.radiusMd);
  drawInnerHighlight(dl, bb.Min, bb.Max, t.radiusMd, t.glassHighlight);
  dl->AddRect(bb.Min, bb.Max, detail::lerpColor(t.inputBorder, t.inputBorderHover, ia.hover), t.radiusMd, 1.0f);
  const float cy = bb.GetCenter().y;
  float x = bb.Min.x + 13.0f;
  drawIcon(dl, IconId::Google, ImVec2(x, std::round(cy - 7.5f)), 15.0f, t.textSecondary);
  x += 15.0f + 7.0f;
  drawText(dl, ImVec2(x, std::round(cy - 12.5f * 0.75f)), label,
           TextStyle{12.5f, 600, hovered || connected ? t.textPrimary : t.textSecondary, 1.5f});
  x += tw + 7.0f;
  const ImVec2 dot(x + 3.5f, cy);
  const bool error = g && g->status == GoogleCalendarStatus::Error;
  if (connected || error) {
    const ImU32 c = error ? t.danger : t.success;
    dl->AddCircleFilled(dot, 3.5f + 2.5f, setAlpha(c, 0.22f), 20);
    dl->AddCircleFilled(dot, 3.5f, c, 20);
  } else {
    dl->AddCircleFilled(dot, 3.5f, t.textTertiary, 20);
  }
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const std::string tip = connected ? "Google Calendar — " + (g->account ? *g->account : std::string("connected"))
                                      : std::string("Connect your Google Calendar");
    tooltip(tip.c_str());
  }
  if (pressed) state().google.open(m.google());
}

// .calendar-page__step / __today
BoxStyle navStyle() {
  const Tokens& t = tokens();
  BoxStyle s;
  s.radius = t.radiusMd;
  s.border = t.inputBorder;
  s.borderHover = t.inputBorderHover;
  s.bg = t.controlBg;
  s.bgHover = t.controlBgHover;
  s.text = t.textSecondary;
  s.textHover = t.textPrimary;
  return s;
}

void applyDebugState(PageState& s, CalendarViewMode view, const cg::TimeWindow& window) {
  CalendarModel& m = CalendarModel::get();
  for (const std::string& tok : s.debug) {
    if (tok == "calendar.form") {
      handleCreateAt(nextHalfHour(), false);
    } else if (tok == "calendar.recurrence") {
      handleCreateAt(nextHalfHour(), false);
      s.form.debugSeedRecurrence();
    } else if (tok == "calendar.google") {
      s.google.open(m.google());
    } else if (tok == "calendar.reminder") {
      showSampleReminderToast();
    } else if (tok == "calendar.edit") {
      for (const CalendarEvent& e : m.events()) {
        bool writable = false;
        for (const auto& c : m.writableCalendars()) writable = writable || c.id == e.calendarId;
        if (writable && e.startMs < window.endMs && e.endMs > window.startMs) {
          s.editingId = e.id;
          s.form.open(&e, e.startMs, e.allDay, m.writableCalendars());
          break;
        }
      }
    }
  }
  (void)view;
}

void drawCalendar(const Route& route) {
  PageState& s = state();
  CalendarModel& m = CalendarModel::get();
  const Tokens& t = tokens();
  const CalendarViewMode view = parseView(route);

  bool firstDebugFrame = false;
  if (!s.initialised) {
    s.initialised = true;
    s.anchorMs = core::nowMs();
    s.debug = debugTokens();
    for (const std::string& tok : s.debug) {
      int y = 0, mo = 0, d = 0;
      if (std::sscanf(tok.c_str(), "calendar.anchor=%d-%d-%d", &y, &mo, &d) == 3) s.anchorMs = core::fromLocal(y, mo - 1, d, 12);
    }
    firstDebugFrame = !s.debug.empty();
  }
  const bool mounted = ImGui::GetFrameCount() > s.lastFrame + 1;
  s.lastFrame = ImGui::GetFrameCount();
  const bool viewChanged = !s.lastView || *s.lastView != view;
  if (viewChanged && view != CalendarViewMode::Month) resetMonthViewState();
  s.lastView = view;

  const cg::TimeWindow window = cg::viewWindow(view, s.anchorMs);
  m.frame(window.startMs, window.endMs);
  if (firstDebugFrame) applyDebugState(s, view, window);

  // ---- Items (cached per view window + data version) ----
  const ItemsKey ik{m.version(), view, window.startMs, window.endMs, s.showAlarms, s.showTasks};
  if (!s.itemsKey || !(*s.itemsKey == ik)) {
    s.itemsKey = ik;
    ++s.itemsGen;
    s.items = cg::buildEventItems(m.events(), m.calendars(), window.startMs, window.endMs);
    if (s.showAlarms) {
      auto alarms = cg::buildAlarmItems(m.alarms(), window.startMs, window.endMs, core::nowMs());
      s.items.insert(s.items.end(), alarms.begin(), alarms.end());
    }
    if (s.showTasks) {
      auto tasks = cg::buildTaskItems(m.tasks(), window.startMs, window.endMs);
      s.items.insert(s.items.end(), tasks.begin(), tasks.end());
    }
  }
  // Rendering the preview through the normal item pipeline means the month grid
  // re-buckets and the time grid re-runs its overlap layout as the pointer moves.
  const DaysKey dk{s.itemsGen, view == CalendarViewMode::Agenda ? 0 : s.drag.previewVersion()};
  if (!s.daysKey || !(*s.daysKey == dk)) {
    s.daysKey = dk;
    s.days.clear();
    if (view == CalendarViewMode::Agenda) {
      const TimeMs start = cg::startOfDay(s.anchorMs);
      for (int i = 0; i < kAgendaDays; ++i) {
        DayData d;
        d.dayStartMs = cg::addDays(start, i);
        d.items = cg::itemsOnDay(s.items, d.dayStartMs);
        s.days.push_back(std::move(d));
      }
    } else {
      const std::vector<CalendarItem> display = applyDragPreview(s.items, s.drag.preview());
      std::vector<TimeMs> starts;
      if (view == CalendarViewMode::Month) {
        const TimeMs g = cg::monthGridStart(s.anchorMs);
        for (int i = 0; i < cg::kMonthGridWeeks * 7; ++i) starts.push_back(cg::addDays(g, i));
      } else if (view == CalendarViewMode::Week) {
        const TimeMs w0 = cg::startOfWeek(s.anchorMs);
        for (int i = 0; i < 7; ++i) starts.push_back(cg::addDays(w0, i));
      } else {
        starts.push_back(cg::startOfDay(s.anchorMs));
      }
      for (TimeMs ds : starts) {
        DayData d;
        d.dayStartMs = ds;
        d.items = cg::itemsOnDay(display, ds);
        if (view != CalendarViewMode::Month) {
          d.layout = cg::layoutDayItems(d.items, ds);
          d.allDay = cg::allDayItems(d.items, ds);
        }
        s.days.push_back(std::move(d));
      }
    }
  }

  // ---- Page box: height 100% of the content area, min-height 560px ----
  ImGuiWindow* win = ImGui::GetCurrentWindow();
  const ImVec2 start = win->DC.CursorPos;
  const float availW = ImGui::GetContentRegionAvail().x;
  const float pageH = std::max(560.0f, std::floor(ImGui::GetContentRegionAvail().y));
  const float pageBottom = start.y + pageH;
  const bool canCreate = !m.writableCalendars().empty();

  pageHeader("Calendar", "Your events, alarms and Google Calendar in one place.", [&] {
    googleButton();
    ImGui::SameLine(0, 8);
    ButtonOptions o{ButtonVariant::Primary, IconId::Plus};
    o.disabled = !canCreate;
    const float gy = ImGui::GetItemRectMin().y;
    const float gh = ImGui::GetItemRectSize().y;
    const ImVec2 bs = buttonSize("New Event", o);
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, std::round(gy + (gh - bs.y) * 0.5f)));
    if (button("New Event##calendar-new", o)) handleCreateAt(nextHalfHour(), false);
  });

  // ---- Toolbar ----
  {
    const ImVec2 p = win->DC.CursorPos;
    // Views switch, right-aligned (measured first so the title can ellipsize).
    std::vector<std::string> labels;
    for (CalendarViewMode v : cg::kCalendarViews) labels.push_back(viewLabel(v));
    float viewsW = 2 + 4;
    for (const auto& l : labels) viewsW += textWidth(l, 12.5f, 600) + 24.0f;
    viewsW += 2.0f * 3;
    const float toolbarH = 12.5f * 1.5f + 10.0f + 6.0f;  // segmented: item + padding 2 + border
    const float cy = p.y + toolbarH * 0.5f;

    BoxStyle step = navStyle();
    step.padding = ImVec2(0, 0);
    step.width = 28.0f;
    step.height = 28.0f;
    step.fontSize = 17.0f;
    step.weight = 400;
    step.lineHeight = 1.0f;
    ImGui::SetCursorScreenPos(ImVec2(p.x, std::round(cy - 14.0f)));
    if (boxButton("##prev", "‹", step)) s.anchorMs = cg::stepAnchor(view, s.anchorMs, -1);
    tooltip("Previous");
    BoxStyle today = navStyle();
    today.padding = ImVec2(12, 5);
    const ImVec2 todaySz = boxSize("Today", today);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 28.0f + 6.0f, std::round(cy - todaySz.y * 0.5f)));
    if (boxButton("##today", "Today", today)) s.anchorMs = core::nowMs();
    ImGui::SetCursorScreenPos(ImVec2(p.x + 28.0f + 6.0f + todaySz.x + 6.0f, std::round(cy - 14.0f)));
    if (boxButton("##next", "›", step)) s.anchorMs = cg::stepAnchor(view, s.anchorMs, 1);
    tooltip("Next");
    const float titleX = p.x + 28.0f + 6.0f + todaySz.x + 6.0f + 28.0f + 6.0f + 8.0f;
    const float titleMax = std::max(0.0f, availW - viewsW - 12.0f - (titleX - p.x));
    TextStyle ts{17.0f, 650, t.onBgText, 1.5f};
    ts.shadow = true;
    ts.letterSpacing = -0.2f;
    drawText(win->DrawList, ImVec2(titleX, cy - 17.0f * 0.75f),
             ellipsize(formatViewTitle(view, s.anchorMs), titleMax, ts), ts);

    ImGui::SetCursorScreenPos(ImVec2(p.x + availW - viewsW, p.y));
    int current = 0;
    for (size_t i = 0; i < cg::kCalendarViews.size(); ++i)
      if (cg::kCalendarViews[i] == view) current = static_cast<int>(i);
    if (segmented("##calendar-views", &current, labels))
      navigate(std::string("/calendar/") + viewSlug(cg::kCalendarViews[static_cast<size_t>(current)]));
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(availW, toolbarH));
    gap(12);
  }

  // ---- Error banner ----
  if (m.error()) {
    const ImVec2 p = win->DC.CursorPos;
    const float h = 12.5f * 1.5f + 16.0f + 2.0f;
    const ImRect r(p, ImVec2(p.x + availW, p.y + h));
    GlassStyle gs;
    gs.rounding = t.radiusMd;
    glassPanel(win->DrawList, r.Min, r.Max, gs);
    win->DrawList->AddRectFilled(r.Min, r.Max, t.dangerSoft, t.radiusMd);
    win->DrawList->AddRect(r.Min, r.Max, setAlpha(t.danger, 0.40f), t.radiusMd, 1.0f);
    drawText(win->DrawList, ImVec2(p.x + 13.0f, p.y + 9.0f), ellipsize(*m.error(), availW - 26.0f - 34.0f, 12.5f, 550),
             TextStyle{12.5f, 550, t.textPrimary, 1.5f});
    const ImRect x(ImVec2(r.Max.x - 13.0f - 22.0f, r.GetCenter().y - 11.0f), ImVec2(r.Max.x - 13.0f, r.GetCenter().y + 11.0f));
    const Hit h2 = hitRect("##dismiss-error", x);
    if (h2.hovered) {
      win->DrawList->AddCircleFilled(x.GetCenter(), 11.0f, t.fillPressed, 20);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const float xw = textWidth("×", 16.0f, 400);
    drawText(win->DrawList, ImVec2(x.GetCenter().x - xw * 0.5f, x.GetCenter().y - 8.0f), "×",
             TextStyle{16.0f, 400, t.textSecondary, 1.0f});
    if (h2.pressed) m.dismissError();
    ImGui::Dummy(ImVec2(availW, h));
    gap(10);
  }

  // ---- Body: view + sidebar ----
  const bool showHint = !canCreate && !m.loading();
  const float hintH = showHint ? 10.0f + 12.5f * 1.5f : 0.0f;
  const float bodyTop = win->DC.CursorPos.y;
  const float bodyH = std::max(100.0f, pageBottom - hintH - bodyTop);
  // The sidebar drops below the grid before it gets too narrow to read.
  const bool narrow = ImGui::GetMainViewport()->Size.x <= 1040.0f;
  ImRect viewBox, sideBox;
  if (narrow) {
    const float sideH = std::min(260.0f, bodyH * 0.4f);
    viewBox = ImRect(ImVec2(start.x, bodyTop), ImVec2(start.x + availW, bodyTop + bodyH - 12.0f - sideH));
    sideBox = ImRect(ImVec2(start.x, viewBox.Max.y + 12.0f), ImVec2(start.x + availW, bodyTop + bodyH));
  } else {
    viewBox = ImRect(ImVec2(start.x, bodyTop), ImVec2(start.x + availW - 12.0f - 214.0f, bodyTop + bodyH));
    sideBox = ImRect(ImVec2(viewBox.Max.x + 12.0f, bodyTop), ImVec2(start.x + availW, bodyTop + bodyH));
  }
  viewBox.Min.x = std::round(viewBox.Min.x);
  viewBox.Max.x = std::round(viewBox.Max.x);
  sideBox.Min.x = std::round(sideBox.Min.x);

  ViewActions actions;
  actions.onSelectItem = handleSelectItem;
  actions.onCreateAt = handleCreateAt;
  actions.onOpenDay = [&s](TimeMs dayStart) {
    s.anchorMs = dayStart;
    navigate("/calendar/day");
  };
  // Month drags move whole days; the time grid moves to the minute.
  s.drag.beginFrame(view == CalendarViewMode::Month ? DragMode::Day : DragMode::Time);
  switch (view) {
    case CalendarViewMode::Month:
      actions.drag = &s.drag;
      monthView(viewBox, s.anchorMs, s.days, actions);
      break;
    case CalendarViewMode::Week:
    case CalendarViewMode::Day:
      actions.drag = &s.drag;
      timeGridView(viewBox, view, s.days, actions, viewChanged || mounted);
      break;
    case CalendarViewMode::Agenda: agendaView(viewBox, s.days, actions); break;
  }
  if (auto commit = s.drag.endFrame()) {
    if (commit->item.eventId) m.moveEvent(*commit->item.eventId, commit->startMs, commit->endMs);
  }

  SidebarActions sa;
  sa.onToggleAlarms = [&s](bool v) { s.showAlarms = v; };
  sa.onToggleTasks = [&s](bool v) { s.showTasks = v; };
  sa.onToggleVisible = [&m](const CalendarCollection& c, bool visible) {
    core::CalendarPatch p;
    p.visible = visible;
    m.updateCalendar(c.id, p);
  };
  sa.onChangeColor = [&m](const CalendarCollection& c, const std::string& color) {
    core::CalendarPatch p;
    p.color = color;
    m.updateCalendar(c.id, p);
  };
  sa.onCreateCalendar = [&m](const std::string& name, const std::string& color) { m.createCalendar(name, color); };
  sa.onDeleteCalendar = [&s](const CalendarCollection& c) {
    s.deletingCalendar = c;
    s.deletingCalendarOpen = true;
  };
  calendarSidebar(sideBox, m.calendars(), s.showAlarms, s.showTasks, sa);

  // ---- Hint ----
  if (showHint) {
    const ImVec2 p(start.x, bodyTop + bodyH + 10.0f);
    drawIcon(win->DrawList, IconId::Alarm, ImVec2(p.x, p.y + (18.75f - 13.0f) * 0.5f), 13.0f, t.onBgText);
    TextStyle hs{12.5f, 550, t.onBgText, 1.5f};
    hs.shadow = true;
    drawText(win->DrawList, ImVec2(p.x + 13.0f + 7.0f, p.y),
             "Every calendar is view-only right now — add one in the sidebar to start creating events.", hs);
  }
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(availW, pageH));

  // ---- Modals ----
  {
    GoogleCalendarModal::Callbacks gc;
    gc.onConnect = [&m] { m.connectGoogle(); };
    gc.onDisconnect = [&m, &s] { m.disconnectGoogle([&s] { s.google.close(); }); };
    gc.onSync = [&m] { m.syncNow(); };
    gc.onSetCredentials = [&m](const std::string& id, const std::string& secret) { m.setCredentials(id, secret); };
    gc.onClearCredentials = [&m] { m.clearCredentials(); };
    s.google.draw(m.google(), m.googleAvailable(), gc);
  }
  {
    EventFormModal::Callbacks fc;
    fc.onOpenTask = openTask;
    if (s.editingId) {
      const Id id = *s.editingId;
      fc.onSubmit = [&m, id](const CalendarEventFormInput& input) { return m.updateEvent(id, input); };
      fc.onDelete = [&s, &m, id] {
        if (const CalendarEvent* e = m.findEvent(id)) {
          s.deleting = *e;
          s.deletingOpen = true;
        }
      };
    } else {
      fc.onSubmit = [&m](const CalendarEventFormInput& input) { return m.createEvent(input); };
    }
    s.form.draw(m.writableCalendars(), m.tasks(), fc);
  }
  if (s.deleting) {
    const std::string desc =
        s.deleting->googleEventId ? "It will also be removed from your Google Calendar." : "This can't be undone.";
    // Kept set after closing: calling the dialog with a false flag is what
    // closes its ImGui popup on the next frame.
    if (confirmDialog("Delete this event?", desc, &s.deletingOpen, "Delete") == ConfirmResult::Confirmed)
      m.removeEvent(s.deleting->id);
  }
  if (s.deletingCalendar) {
    if (confirmDialog("Delete \"" + s.deletingCalendar->name + "\"?",
                      "Every event on this calendar will be deleted too. This can't be undone.", &s.deletingCalendarOpen,
                      "Delete") == ConfirmResult::Confirmed)
      m.removeCalendar(s.deletingCalendar->id);
  }
}

}  // namespace

SHIBA_SCREEN("calendar", drawCalendar);

}  // namespace shiba::ui::calendar
