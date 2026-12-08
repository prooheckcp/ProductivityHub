#include "util.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "shiba/ui/draw.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::detail {
namespace {
constexpr float kPanelMargin = 28.0f;  // room for shadow-md (0 6px 20px)
}

std::string_view visibleLabel(std::string_view label) {
  const size_t p = label.find("##");
  return p == std::string_view::npos ? label : label.substr(0, p);
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t) { return mix(b, a, t); }

void drawDashedRoundedRect(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 col, float thickness,
                           float dash, float gapLen) {
  // Inset by half the stroke like a CSS border, then walk the outline path.
  const float h = thickness * 0.5f;
  dl->PathClear();
  dl->PathRect(ImVec2(min.x + h, min.y + h), ImVec2(max.x - h, max.y - h), std::max(0.0f, rounding - h));
  std::vector<ImVec2> pts(dl->_Path.Data, dl->_Path.Data + dl->_Path.Size);
  dl->PathClear();
  if (pts.size() < 2) return;
  pts.push_back(pts.front());
  float phase = 0.0f;  // distance into the current dash+gap period
  const float period = dash + gapLen;
  for (size_t i = 0; i + 1 < pts.size(); ++i) {
    ImVec2 a = pts[i];
    const ImVec2 b = pts[i + 1];
    float segLen = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    if (segLen <= 0) continue;
    const ImVec2 dir((b.x - a.x) / segLen, (b.y - a.y) / segLen);
    while (segLen > 0) {
      const bool drawing = phase < dash;
      const float left = drawing ? dash - phase : period - phase;
      const float step = std::min(left, segLen);
      const ImVec2 c(a.x + dir.x * step, a.y + dir.y * step);
      if (drawing) dl->AddLine(a, c, col, thickness);
      a = c;
      segLen -= step;
      phase = std::fmod(phase + step, period);
    }
  }
}

ImU32 styleAlpha(ImU32 c) { return withAlpha(c, ImGui::GetStyle().Alpha); }

bool beginPanelPopup(const char* id, ImVec2 panelPos, const PanelStyle& style) {
  if (!ImGui::IsPopupOpen(id)) return false;
  const float w = style.width + 2 * kPanelMargin;
  ImGui::SetNextWindowPos(ImVec2(panelPos.x - kPanelMargin, panelPos.y - kPanelMargin));
  ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, FLT_MAX));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kPanelMargin + style.padding.x, kPanelMargin + style.padding.y));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
  const bool open = ImGui::BeginPopup(id, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                                              ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                              ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar(3);
  if (!open) return false;
  const Tokens& t = tokens();
  const ImRect r = currentPanelRect();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawShadow(dl, r.Min, r.Max, style.rounding, t.shadowMd);
  dl->AddRectFilled(r.Min, r.Max, t.surface, style.rounding);
  dl->AddRect(r.Min, r.Max, t.border, style.rounding, 1.0f);
  // Clicks in the transparent margin are outside the panel too.
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !r.Contains(ImGui::GetIO().MousePos) &&
      ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
    ImGui::CloseCurrentPopup();
  if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
  return true;
}

ImRect currentPanelRect() {
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  return ImRect(ImVec2(w->Pos.x + kPanelMargin, w->Pos.y + kPanelMargin),
                ImVec2(w->Pos.x + w->Size.x - kPanelMargin, w->Pos.y + w->Size.y - kPanelMargin));
}

void endPanelPopup() { ImGui::EndPopup(); }

}  // namespace shiba::ui::detail
