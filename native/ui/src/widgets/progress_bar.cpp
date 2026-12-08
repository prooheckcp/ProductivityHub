#include "shiba/ui/widgets/progress_bar.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

void progressBar(float percent, const std::string* label, const char* idStr) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const ImGuiID id = window->GetID(idStr);
  const Tokens& t = tokens();
  const float clamped = std::clamp(percent, 0.0f, 100.0f);
  const std::string text = label ? *label : std::to_string(static_cast<int>(std::floor(clamped + 0.5f))) + "%";
  const TextStyle ls{11.0f, 600, t.textTertiary, 1.5f};
  const float labelW = textSize(text, ls.size, ls.weight).x;
  const float rowH = lineBox(ls);
  const float avail = ImGui::GetContentRegionAvail().x;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + avail, window->DC.CursorPos.y + rowH));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return;
  ImDrawList* dl = window->DrawList;
  const float trackW = std::max(0.0f, avail - labelW - 8.0f);  // gap: 8px
  const float ty = bb.Min.y + (rowH - 6.0f) * 0.5f;
  const ImVec2 tmin(bb.Min.x, ty), tmax(bb.Min.x + trackW, ty + 6.0f);
  dl->AddRectFilled(tmin, tmax, t.surfaceSunken, 3.0f);
  const float shown = tween(id, clamped, 200, Ease::Ease);  // transition: width 200ms ease
  const float fillW = trackW * shown / 100.0f;
  if (fillW > 0.5f) fillAccentGradient(dl, tmin, ImVec2(tmin.x + fillW, tmax.y), 3.0f);
  drawText(dl, ImVec2(bb.Min.x + trackW + 8.0f, bb.Min.y), text, ls);
}

}  // namespace shiba::ui
