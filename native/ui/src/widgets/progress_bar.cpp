#include "shiba/ui/widgets/progress_bar.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

void progressBar(float percent, const std::string* label, const char* idStr) { progressBar(percent, label, idStr, ProgressBarOptions{}); }

void progressBar(float percent, const std::string* label, const char* idStr, const ProgressBarOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const ImGuiID id = window->GetID(idStr);
  const Tokens& t = tokens();
  const float clamped = std::clamp(percent, 0.0f, 100.0f);
  const std::string text = label ? *label : std::to_string(static_cast<int>(std::floor(clamped + 0.5f))) + "%";
  TextStyle ls{11.5f, 600, o.labelColor ? o.labelColor : (o.onWallpaper ? t.onBgText : t.textSecondary), 1.5f};
  ls.tabular = true;
  ls.shadow = o.onWallpaper;
  const float labelW = textSize(text, ls).x;
  const float rowH = lineBox(ls);
  const float avail = ImGui::GetContentRegionAvail().x;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + avail, window->DC.CursorPos.y + rowH));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return;
  ImDrawList* dl = window->DrawList;
  const float trackW = std::max(0.0f, avail - labelW - 8.0f);  // gap: 8px
  const float ty = bb.Min.y + (rowH - 6.0f) * 0.5f;
  const ImVec2 tmin(bb.Min.x, ty), tmax(bb.Min.x + trackW, ty + 6.0f);
  const ImU32 track = o.onWallpaper ? setAlpha(t.onBgText, 0.24f) : t.dark ? setAlpha(IM_COL32_WHITE, 0.12f) : rgba(10, 14, 24, 0.08f);
  dl->AddRectFilled(tmin, tmax, track, 3.0f);
  const float shown = tween(id, clamped, 240, Ease::Spring);
  const float fillW = trackW * shown / 100.0f;
  if (fillW > 0.5f) fillAccentSheen(dl, tmin, ImVec2(tmin.x + std::max(fillW, 6.0f), tmax.y), 3.0f);
  drawText(dl, ImVec2(bb.Min.x + trackW + 8.0f, bb.Min.y), text, ls);
}

}  // namespace shiba::ui
