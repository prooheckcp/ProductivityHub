// features/achievements/AchievementToast.tsx + .css, and the ThemeContext part
// that keeps the unlocked-achievement set current (theme unlocks read it).
//
// Both start at the first frame: a static registration posts to the MainQueue,
// which the app drains once the stores are open. From then on:
//   - kAchievementsChanged / kAchievementsUnlocked / kIdentityChanged reload the
//     progress and call ui::app().setUnlockedAchievements(),
//   - kAchievementsUnlocked (payload: array of ids) queues one toast per id.
// SHIBA_DEBUG_STATE containing "toast" shows two sample toasts (screenshots).
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <set>
#include <string>

#include "achievements_common.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::achievements {
namespace {

// ---- Progress cache ---------------------------------------------------------------------

AchievementProgress g_progress;
bool g_progressLoaded = false;

void reloadProgress() {
  g_progress = AchievementProgress{};
  if (auto db = app().db()) g_progress = core::getAchievementProgress(*db);
  g_progressLoaded = true;
  std::set<std::string> ids;
  for (const auto& [id, at] : g_progress.unlocked) ids.insert(id);
  app().setUnlockedAchievements(std::move(ids));
  requestRedraw();
}

// ---- Toasts -----------------------------------------------------------------------------

struct Toast {
  std::string key;
  AchievementDef def;
  double shownAt = 0;  // ImGui time of first draw, for the entrance
};
std::deque<Toast> g_toasts;
double g_lastChange = 0;  // the 5 s countdown restarts whenever the list changes (useEffect on [toasts])
int g_stamp = 0;
constexpr double kVisibleS = 5.0;

double nowS() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void pushToasts(const std::vector<std::string>& ids) {
  const int stamp = ++g_stamp;
  int i = 0;
  for (const std::string& id : ids) {
    for (const AchievementDef& def : core::achievementDefs()) {
      if (def.id != id) continue;
      g_toasts.push_back({std::to_string(stamp) + "-" + std::to_string(i++) + "-" + id, def, -1.0});
    }
  }
  g_lastChange = nowS();
  requestRedraw();
}

// cubic-bezier(0.16, 1, 0.3, 1) (easeOutExpo-like), solved numerically.
float easeOutToast(float t) {
  auto bez = [](float a, float b, float u) { return 3 * a * u * (1 - u) * (1 - u) + 3 * b * u * u * (1 - u) + u * u * u; };
  float lo = 0, hi = 1;
  for (int i = 0; i < 24; ++i) {
    const float mid = (lo + hi) * 0.5f;
    (bez(0.16f, 0.3f, mid) < t ? lo : hi) = mid;
  }
  return bez(1.0f, 1.0f, (lo + hi) * 0.5f);
}

bool drawToasts() {
  if (g_toasts.empty()) return false;
  const double now = nowS();
  if (now - g_lastChange >= kVisibleS) {
    g_toasts.pop_front();
    g_lastChange = now;
    if (g_toasts.empty()) return false;
  }
  requestRedrawIn(static_cast<int>((kVisibleS - (now - g_lastChange)) * 1000.0) + 1);

  const Tokens& t = tokens();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  constexpr float kW = 300.0f, kPadX = 14.0f, kPadY = 12.0f, kMargin = 40.0f;
  TextStyle kicker = t.type.label;  // "ACHIEVEMENT UNLOCKED": small caps in the accent
  kicker.color = t.accentText;
  const TextStyle& titleStyle = t.type.subheading;
  TextStyle descStyle = t.type.caption;
  descStyle.color = t.textSecondary;
  const float textH = lineBox(kicker) + 1.0f + lineBox(titleStyle) + 1.0f + lineBox(descStyle);
  const float h = std::round(std::max(42.0f, textH) + 2 * kPadY + 2.0f);
  const float listH = g_toasts.size() * h + (g_toasts.size() - 1) * 10.0f;
  // .achievement-toasts: fixed, top 20px, right 20px, column, gap 10px, z-index 1000.
  const ImVec2 origin(vp->Pos.x + vp->Size.x - 20.0f - kW, vp->Pos.y + 20.0f);
  ImGui::SetNextWindowPos(ImVec2(origin.x - kMargin, origin.y - kMargin));
  ImGui::SetNextWindowSize(ImVec2(kW + 2 * kMargin, listH + 2 * kMargin));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##achievement-toasts", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar();
  ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
  ImDrawList* dl = ImGui::GetWindowDrawList();
  std::string dismiss;
  float y = origin.y;
  for (Toast& toast : g_toasts) {
    if (toast.shownAt < 0) toast.shownAt = ImGui::GetTime();
    // achievement-toast-in: 0.4s, from opacity 0, translateX(24px) scale(.96).
    const float p = std::clamp(static_cast<float>((ImGui::GetTime() - toast.shownAt) / 0.4), 0.0f, 1.0f);
    if (p < 1.0f) requestRedraw();
    const float e = easeOutToast(p);
    const float dx = (1.0f - e) * 24.0f;
    const ImRect bb(ImVec2(origin.x, y), ImVec2(origin.x + kW, y + h));
    ImGui::SetCursorScreenPos(bb.Min);
    ImGui::PushID(toast.key.c_str());
    const ImGuiID id = ImGui::GetID("##toast");
    ImGui::ItemSize(bb);
    ImGui::ItemAdd(bb, id);
    bool hovered = false, held = false;
    if (ImGui::ButtonBehavior(bb, id, &hovered, &held)) dismiss = toast.key;
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();

    const int vtx = dl->VtxBuffer.Size;
    const ImVec2 mn = bb.Min, mx = bb.Max;
    // Floating raised glass card (the toast recipe).
    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = 10.0f;
    gs.elevation = 1.0f;
    glassPanel(dl, mn, mx, gs);
    // Badge: 42px accent tile, category icon 20, trophy dot bottom-right.
    const ImVec2 badge(mn.x + 1 + kPadX, std::round(mn.y + (h - 42.0f) * 0.5f));
    fillAccentSheen(dl, badge, ImVec2(badge.x + 42, badge.y + 42), t.radiusMd + space::x0_5);
    drawIcon(dl, categoryIcon(toast.def.category), ImVec2(badge.x + 11, badge.y + 11), 20.0f, t.accentContrast);
    const ImVec2 trophyC(badge.x + 42 + 3 - 9, badge.y + 42 + 3 - 9);
    dl->AddCircleFilled(trophyC, 11.0f, ringColor(), 24);
    dl->AddCircleFilled(trophyC, 9.0f, t.warning, 24);
    drawIcon(dl, IconId::Trophy, ImVec2(trophyC.x - 5.5f, trophyC.y - 5.5f), 11.0f, onFill(t.warning));
    // Text column.
    const float tx = badge.x + 42 + 12;
    const float tw = mx.x - 1 - kPadX - tx;
    float ty = std::round(mn.y + (h - textH) * 0.5f);
    drawText(dl, ImVec2(tx, ty), "Achievement unlocked", kicker);
    ty += lineBox(kicker) + 1.0f;
    drawText(dl, ImVec2(tx, ty), ellipsize(toast.def.title, tw, titleStyle), titleStyle);
    ty += lineBox(titleStyle) + 1.0f;
    drawText(dl, ImVec2(tx, ty), ellipsize(toast.def.description, tw, descStyle), descStyle);

    if (p < 1.0f) {
      scaleVertices(dl, vtx, ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f), ImVec2(0.96f + 0.04f * e, 0.96f + 0.04f * e));
      translateVertices(dl, vtx, ImVec2(dx, 0));
      for (int v = vtx; v < dl->VtxBuffer.Size; ++v) dl->VtxBuffer[v].col = withAlpha(dl->VtxBuffer[v].col, e);
    }
    y += h + 10.0f;
  }
  ImGui::End();
  if (!dismiss.empty()) {
    g_toasts.erase(std::remove_if(g_toasts.begin(), g_toasts.end(), [&](const Toast& x) { return x.key == dismiss; }),
                   g_toasts.end());
    g_lastChange = nowS();
  }
  return false;  // takes no room in the bottom-right floating stack
}

void start() {
  auto& bus = core::EventBus::instance();
  auto reload = [](const nlohmann::json&) { core::MainQueue::instance().post(reloadProgress); };
  bus.subscribe(core::topics::kAchievementsChanged, reload);
  bus.subscribe(core::topics::kIdentityChanged, reload);
  bus.subscribe(core::topics::kAchievementsUnlocked, [](const nlohmann::json& payload) {
    std::vector<std::string> ids;
    if (payload.is_array())
      for (const auto& v : payload)
        if (v.is_string()) ids.push_back(v.get<std::string>());
    core::MainQueue::instance().post([ids] {
      reloadProgress();
      pushToasts(ids);
    });
  });
  reloadProgress();
  addFloatingWidget("achievement-toasts", -1000, drawToasts);
  if (const char* dbg = std::getenv("SHIBA_DEBUG_STATE"); dbg && std::string(dbg).find("toast") != std::string::npos) {
    const auto& defs = core::achievementDefs();
    if (defs.size() >= 2) pushToasts({defs[0].id, defs[1].id});
  }
}

// Runs on the UI thread at the first MainQueue drain (after the stores open).
const bool g_registered = [] {
  core::MainQueue::instance().post(start);
  return true;
}();

}  // namespace

const AchievementProgress& progress() {
  if (!g_progressLoaded) reloadProgress();
  return g_progress;
}

IconId categoryIcon(AchievementCategory category) {
  switch (category) {
    case AchievementCategory::Timers: return IconId::Timer;
    case AchievementCategory::TimerUsage: return IconId::Chart;
    case AchievementCategory::Tasks: return IconId::Checklist;
    case AchievementCategory::Devtools: return IconId::Code;
    case AchievementCategory::Coding: return IconId::Code;
    case AchievementCategory::Notes: return IconId::Note;
    case AchievementCategory::NoteCells: return IconId::Table;
    case AchievementCategory::Games: return IconId::Gamepad;
  }
  return IconId::Trophy;
}

std::string localeDate(TimeMs ms) {
  const core::LocalTime lt = core::toLocal(ms);
  return std::to_string(lt.month + 1) + "/" + std::to_string(lt.day) + "/" + std::to_string(lt.year);
}

ImU32 ringColor() {
  // The cut-out ring around small badges: the glass tint made opaque, so it
  // reads as "the card" on both chromes.
  return setAlpha(tokens().glassTint, 1.0f);
}

ImU32 onFill(ImU32 fill) {
  // White on darker status fills, ink on light ones (the dark chrome's bright
  // greens and ambers). Ink = the light chrome's text colour.
  return luminance(fill) > 0.45f ? IM_COL32(10, 14, 24, 235) : IM_COL32_WHITE;
}

void drawCheckBadge(ImDrawList* dl, ImVec2 center, float size, float checkSize, float ring) {
  const Tokens& t = tokens();
  if (ring > 0) dl->AddCircleFilled(center, size * 0.5f, ringColor(), 24);
  dl->AddCircleFilled(center, size * 0.5f - ring, t.success, 24);
  drawIcon(dl, IconId::Check, ImVec2(center.x - checkSize * 0.5f, center.y - checkSize * 0.5f), checkSize, onFill(t.success));
}

}  // namespace shiba::ui::achievements
