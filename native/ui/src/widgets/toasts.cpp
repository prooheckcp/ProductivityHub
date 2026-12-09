#include "shiba/ui/widgets/toasts.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <vector>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {
namespace {

constexpr double kLifetime = 4.0;   // seconds on screen
constexpr float kWidth = 320.0f;

struct Toast {
  std::string text;
  std::string kind;
  double createdAt = -1;  // set on first draw (ImGui time)
  int serial = 0;
};
std::deque<Toast> g_toasts;
int g_serial = 0;
bool g_subscribed = false;

}  // namespace

void showToast(const std::string& text, const std::string& kind) {
  g_toasts.push_back(Toast{text, kind.empty() ? "info" : kind, -1, ++g_serial});
  while (g_toasts.size() > 4) g_toasts.pop_front();
  requestRedraw();
}

void initToasts() {
  if (g_subscribed) return;
  g_subscribed = true;
  core::EventBus::instance().subscribe(core::topics::kToast, [](const nlohmann::json& payload) {
    std::string text, kind = "info";
    if (payload.is_object()) {
      text = payload.value("text", std::string());
      kind = payload.value("kind", std::string("info"));
    } else if (payload.is_string()) {
      text = payload.get<std::string>();
    }
    if (text.empty()) return;
    // Handlers run on the publishing thread; the toast list is UI-thread only.
    core::MainQueue::instance().post([text, kind] { showToast(text, kind); });
  });
}

void drawToasts() {
  if (g_toasts.empty()) return;
  const double now = ImGui::GetTime();
  const Tokens& t = tokens();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  float y = vp->Pos.y + 20.0f;
  double nextExpiry = 1e9;
  for (auto it = g_toasts.begin(); it != g_toasts.end();) {
    if (it->createdAt < 0) it->createdAt = now;
    const double age = now - it->createdAt;
    if (age >= kLifetime) {
      it = g_toasts.erase(it);
      continue;
    }
    nextExpiry = std::min(nextExpiry, kLifetime - age);
    // Enter like .recurring-toast: 0.4s cubic-bezier(.16, 1, .3, 1), fade out over the last 0.25s.
    const float in = ease(Ease::Spring, static_cast<float>(std::min(1.0, age / 0.4)));
    const float out = static_cast<float>(std::clamp((kLifetime - age) / 0.25, 0.0, 1.0));
    const float a = in * out;
    if (age < 0.4 || kLifetime - age < 0.25) requestRedraw();
    const TextStyle ts{13.0f, 500, withAlpha(t.textPrimary, a), 1.45f, true, kWidth - 28.0f - 14.0f};
    // Greedy wrap at spaces against the wrap width.
    std::vector<std::string_view> lines;
    for (std::string_view rest = it->text; !rest.empty();) {
      size_t take = rest.size();
      while (take > 1 && textSize(rest.substr(0, take), ts.size, ts.weight).x > ts.wrapWidth) {
        const size_t sp = rest.substr(0, take).find_last_of(' ');
        take = (sp == std::string_view::npos || sp == 0) ? take - 1 : sp;
        while (take > 1 && (static_cast<unsigned char>(rest[take]) & 0xC0) == 0x80) --take;  // whole codepoints
      }
      lines.push_back(rest.substr(0, take));
      rest.remove_prefix(take);
      while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
    }
    const float h = static_cast<float>(std::max<size_t>(1, lines.size())) * ts.size * ts.lineHeight + 24.0f;
    const float x = std::round(vp->Pos.x + (vp->Size.x - kWidth) * 0.5f);
    const float dy = (1.0f - in) * -12.0f;
    const ImVec2 min(x, y + dy), max(x + kWidth, y + dy + h);
    GlassStyle gs;
    gs.level = GlassLevel::Raised;
    gs.rounding = 14.0f;
    gs.opacity = a;
    gs.elevation = 1.0f;
    glassPanel(dl, min, max, gs);
    // Kind: a small status dot with a soft halo.
    const ImU32 badge = it->kind == "error" ? t.danger : it->kind == "success" ? t.success : t.accentText;
    const ImVec2 dot(min.x + 15.0f, min.y + 12.0f + ts.size * ts.lineHeight * 0.5f);
    dl->AddCircleFilled(dot, 6.0f, withAlpha(badge, 0.2f * a), 24);
    dl->AddCircleFilled(dot, 3.5f, withAlpha(badge, a), 24);
    float ty = min.y + 12.0f;
    for (std::string_view line : lines) {
      drawText(dl, ImVec2(min.x + 28.0f, ty), line, ts);
      ty += ts.size * ts.lineHeight;
    }
    y += h + 10.0f;
    ++it;
  }
  if (!g_toasts.empty()) requestRedrawIn(static_cast<int>(nextExpiry * 1000.0) + 1);
}

}  // namespace shiba::ui
