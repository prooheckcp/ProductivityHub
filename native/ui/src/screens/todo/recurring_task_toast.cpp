// RecurringTaskToast.tsx + .css: "Recurring task due" popups, top-left, 6 s
// each (oldest first), click to dismiss. Listens to topics::kRecurringTaskDue
// ({id, name}) published by the engine's recurring-task watcher.
//
// AppLayout mounts the React component globally. The native layout is a shared
// file, so this registers itself as a floating widget that draws its own
// top-left window and takes no space in the bottom-right stack (see the report
// for the one-line app_layout.cpp alternative).
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <deque>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::todo {
namespace {

constexpr double kVisibleSeconds = 6.0;

struct Toast {
  int key;
  std::string name;
  double shownAt;  // ImGui time when it reached the front (timer runs for the first only)
  double createdAt;
};
std::deque<Toast> g_toasts;
int g_nextKey = 1;

bool drawToastStack();

void ensureRegistered() {
  static bool registered = false;
  if (registered) return;
  registered = true;
  addFloatingWidget("recurring-task-toasts", -1000, [] {
    drawToastStack();
    return false;  // never takes space in the floating stack
  });
}

void push(const std::string& name) {
  ensureRegistered();
  const double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
  g_toasts.push_back(Toast{g_nextKey++, name, now, now});
  requestRedraw();
}

// Subscribed at start-up; the handler hops to the UI thread.
[[maybe_unused]] const core::EventBus::SubscriptionId g_subscription = core::EventBus::instance().subscribe(
    core::topics::kRecurringTaskDue, [](const nlohmann::json& payload) {
      std::string name = payload.is_object() ? payload.value("name", std::string()) : std::string();
      core::MainQueue::instance().post([name] { push(name); });
    });

bool drawToastStack() {
  if (g_toasts.empty()) return false;
  const double now = ImGui::GetTime();
  // useEffect: one timeout for the head of the queue.
  if (now - g_toasts.front().shownAt >= kVisibleSeconds) {
    g_toasts.pop_front();
    if (!g_toasts.empty()) g_toasts.front().shownAt = now;
    requestRedraw();
    if (g_toasts.empty()) return false;
  }
  requestRedrawIn(static_cast<int>(std::max(16.0, (kVisibleSeconds - (now - g_toasts.front().shownAt)) * 1000.0)));
  const Tokens& t = tokens();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float shadowPad = 40.0f;
  ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 20 - shadowPad, vp->Pos.y + 20 - shadowPad));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(shadowPad, shadowPad));
  ImGui::Begin("##recurring-toasts", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  ImGui::PopStyleVar();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  std::optional<int> dismiss;
  for (size_t i = 0; i < g_toasts.size(); ++i) {
    const Toast& toast = g_toasts[i];
    if (i > 0) ImGui::Dummy(ImVec2(0, 10));
    // Entrance: 0.4s cubic-bezier(.16, 1, .3, 1) from translateX(-24px) scale(.96), opacity 0.
    const float p = std::clamp(static_cast<float>((now - toast.createdAt) / 0.4), 0.0f, 1.0f);
    const float e = 1.0f - std::pow(1.0f - p, 4.0f);
    if (p < 1.0f) requestRedraw();
    const ImVec2 base = ImGui::GetCursorScreenPos();
    const float h = 12 * 2 + 42 + 2;
    ImGui::PushID(toast.key);
    if (ImGui::InvisibleButton("##toast", ImVec2(300, h))) dismiss = toast.key;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    const int vtx = dl->VtxBuffer.Size;
    const ImVec2 a(base.x, base.y), b(base.x + 300, base.y + h);
    GlassStyle gs;  // floating card: raised glass
    gs.level = GlassLevel::Raised;
    gs.rounding = 10.0f;
    gs.elevation = 1.0f;
    glassPanel(dl, a, b, gs);
    const ImVec2 ba(a.x + 15, a.y + 13), bb(ba.x + 42, ba.y + 42);
    fillAccentSheen(dl, ba, bb, t.radiusMd + 2.0f);
    drawIcon(dl, IconId::Repeat, ImVec2(ba.x + 11, ba.y + 11), 20.0f, t.accentContrast);
    const float tx = bb.x + 12, tw = b.x - 15 - tx;
    TextStyle ls = t.type.label;
    ls.color = t.accentText;
    TextStyle ns = t.type.subheading;
    TextStyle ss = t.type.caption;
    ss.color = t.textSecondary;
    const float textH = lineBox(ls) + 1 + lineBox(ns) + 1 + lineBox(ss);
    float ty = std::round(a.y + (h - textH) * 0.5f);
    drawText(dl, ImVec2(tx, ty), "Recurring task due", ls);
    ty += lineBox(ls) + 1;
    drawText(dl, ImVec2(tx, ty), ellipsize(toast.name, tw, ns), ns);
    ty += lineBox(ns) + 1;
    drawText(dl, ImVec2(tx, ty), "Time to do it again", ss);
    if (e < 1.0f) {
      scaleVertices(dl, vtx, ImVec2(a.x + 150, a.y + h * 0.5f), ImVec2(0.96f + 0.04f * e, 0.96f + 0.04f * e));
      translateVertices(dl, vtx, ImVec2(-24.0f * (1.0f - e), 0));
      for (int v = vtx; v < dl->VtxBuffer.Size; ++v) {
        ImU32& c = dl->VtxBuffer[v].col;
        const unsigned al = (c >> IM_COL32_A_SHIFT) & 0xFF;
        c = (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(al * e) << IM_COL32_A_SHIFT);
      }
    }
  }
  ImGui::End();
  if (dismiss) {
    const bool wasFront = !g_toasts.empty() && g_toasts.front().key == *dismiss;
    std::erase_if(g_toasts, [&](const Toast& x) { return x.key == *dismiss; });
    if (wasFront && !g_toasts.empty()) g_toasts.front().shownAt = now;
    requestRedraw();
  }
  return false;
}

}  // namespace

void showRecurringTaskToastForDebug(const std::string& name) { push(name); }

}  // namespace shiba::ui::todo
