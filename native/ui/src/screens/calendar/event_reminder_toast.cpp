// Port of features/calendar/EventReminderToast.tsx + .css: the engine
// publishes a reminder coming due (topics::kCalendarReminder) and this shows it
// in-app, bottom-left. In Electron it lives in AppLayout so a reminder lands on
// any page; app_layout.cpp is shared, so this hooks in through the floating
// widget stack instead (drawing its own window in the free bottom-left corner).
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

#include "calendar_widgets.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/floating_widgets.hpp"

namespace shiba::ui::calendar {
namespace {

constexpr double kVisibleS = 9.0;
constexpr float kWidth = 310.0f;

struct Toast {
  CalendarReminder reminder;
  std::string key;
  double shownAt = 0;
};

std::vector<Toast> g_toasts;
double g_lastChange = 0;  // the TS timeout restarts whenever the list changes
bool g_registered = false;

double now() { return ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0; }

bool drawToasts();

void push(const CalendarReminder& r) {
  // The same event can legitimately fire twice (a 1-day and a 10-min
  // reminder), so the key includes the offset rather than just the id.
  Toast toast{r, r.eventId + "-" + std::to_string(r.minutesBefore) + "-" + std::to_string(r.startMs), now()};
  g_toasts.push_back(std::move(toast));
  g_lastChange = now();
  if (!g_registered) {
    addFloatingWidget("calendar-event-reminders", 1000, drawToasts);
    g_registered = true;
  }
  requestRedraw();
}

bool drawToasts() {
  if (g_toasts.empty()) return false;
  const double t0 = now();
  if (t0 - g_lastChange >= kVisibleS) {
    g_toasts.erase(g_toasts.begin());
    g_lastChange = t0;
    if (g_toasts.empty()) return false;
  }
  requestRedrawIn(static_cast<int>((kVisibleS - (t0 - g_lastChange)) * 1000.0) + 16);

  const Tokens& t = tokens();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  // Toast heights: padding 12px + max(badge 38, text column).
  const float textH = 10.5f * 1.5f + 1 + 13.5f * 1.5f + 1 + 11.5f * 1.5f;
  const float h = 24.0f + 2.0f + std::max(38.0f, textH);
  const float totalH = static_cast<float>(g_toasts.size()) * h + static_cast<float>(g_toasts.size() - 1) * 10.0f;
  const float margin = 40.0f;  // room for the shadow inside the window
  ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 20.0f - margin, vp->Pos.y + vp->Size.y - 20.0f - totalH - margin));
  ImGui::SetNextWindowSize(ImVec2(kWidth + 2 * margin, totalH + 2 * margin));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##calendar-reminder-toasts", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float y = ImGui::GetWindowPos().y + margin;
  const float x = ImGui::GetWindowPos().x + margin;
  std::string dismiss;
  for (const Toast& toast : g_toasts) {
    // event-toast-in: 0.4s, from translateX(-24px) scale(.96) and transparent.
    const float p = std::clamp(static_cast<float>((t0 - toast.shownAt) / 0.4), 0.0f, 1.0f);
    if (p < 1.0f) requestRedraw();
    const float e = ease(Ease::Spring, p);
    const float dx = -24.0f * (1.0f - e);
    const float alpha = e;
    const ImRect r(ImVec2(x + dx, y), ImVec2(x + dx + kWidth, y + h));
    const int vtx = dl->VtxBuffer.Size;
    Shadow sh{12.0f, 32.0f, rgba(0, 0, 0, 0.18f * alpha)};
    drawShadow(dl, r.Min, r.Max, t.radiusMd, sh);
    dl->AddRectFilled(r.Min, r.Max, withAlpha(t.surface, alpha), t.radiusMd);
    dl->AddRect(r.Min, r.Max, withAlpha(t.border, alpha), t.radiusMd, 1.0f);
    const ImVec2 badge(r.Min.x + 15.0f, r.GetCenter().y - 19.0f);
    fillRoundedGradient(dl, badge, ImVec2(badge.x + 38.0f, badge.y + 38.0f), 999.0f, 135.0f, withAlpha(t.accent, alpha),
                        withAlpha(t.accent2, alpha));
    drawIcon(dl, IconId::Calendar, ImVec2(badge.x + 9.0f, badge.y + 9.0f), 20.0f, withAlpha(t.accentContrast, alpha));
    const float tx = badge.x + 38.0f + 12.0f;
    const float tw = r.Max.x - 15.0f - tx;
    float ty = r.GetCenter().y - textH * 0.5f;
    drawSpacedText(dl, ImVec2(tx, ty), "UPCOMING EVENT", TextStyle{10.5f, 700, withAlpha(t.textTertiary, alpha), 1.5f}, 0.05f);
    ty += 10.5f * 1.5f + 1.0f;
    drawText(dl, ImVec2(tx, ty), ellipsize(toast.reminder.title, tw, 13.5f, 650),
             TextStyle{13.5f, 650, withAlpha(t.textPrimary, alpha), 1.5f});
    ty += 13.5f * 1.5f + 1.0f;
    drawText(dl, ImVec2(tx, ty), ellipsize(toast.reminder.detail, tw, 11.5f, 400),
             TextStyle{11.5f, 400, withAlpha(t.textSecondary, alpha), 1.5f});
    if (p < 1.0f) scaleVertices(dl, vtx, r.GetCenter(), ImVec2(0.96f + 0.04f * e, 0.96f + 0.04f * e));
    ImGui::PushID(toast.key.c_str());
    const Hit hit = hitRect("##toast", r);
    ImGui::PopID();
    if (hit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (hit.pressed) {
      // Jump to the day the event is on, which is the thing you want to see
      // when a reminder tells you something is about to start.
      navigate("/calendar/day");
      dismiss = toast.key;
    }
    y += h + 10.0f;
  }
  ImGui::End();
  if (!dismiss.empty()) {
    g_toasts.erase(std::remove_if(g_toasts.begin(), g_toasts.end(), [&](const Toast& t2) { return t2.key == dismiss; }),
                   g_toasts.end());
    g_lastChange = now();
    requestRedraw();
  }
  return false;  // takes no space in the bottom-right stack
}

// Subscribed at startup so a reminder lands whichever page is open.
struct Subscription {
  Subscription() {
    core::EventBus::instance().subscribe(core::topics::kCalendarReminder, [](const nlohmann::json& payload) {
      CalendarReminder reminder;
      try {
        reminder = payload.get<CalendarReminder>();
      } catch (...) {
        return;
      }
      core::MainQueue::instance().post([reminder] { push(reminder); });
    });
  }
};
const Subscription g_subscription;

}  // namespace

// Debug hook (SHIBA_DEBUG_STATE=calendar.reminder): shows a sample toast.
void showSampleReminderToast() {
  CalendarReminder r;
  r.eventId = "debug";
  r.title = "Team sync";
  r.detail = "Starts in 10 minutes · 3:00 PM";
  r.startMs = core::nowMs();
  r.minutesBefore = 10;
  push(r);
  // Screenshot frames would otherwise catch the entrance mid-way.
  g_toasts.back().shownAt = now() - 1.0;
}

}  // namespace shiba::ui::calendar
