#include "shiba/ui/widgets/empty_state.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "util.hpp"

namespace shiba::ui {

void emptyState(const std::string& title, const std::string& description, const std::function<void()>& action) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const Tokens& t = tokens();
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  ImGui::PushID("##empty-state");
  ImDrawListSplitter split;
  split.Split(window->DrawList, 2);
  split.SetCurrentChannel(window->DrawList, 1);
  // padding: 56px 24px; column, centred, gap 6px.
  const float innerW = avail - 48.0f;
  ImGui::SetCursorScreenPos(ImVec2(start.x + 24.0f, start.y + 56.0f));
  ImGui::BeginGroup();
  text(title, TextStyle{14.5f, 600, t.textPrimary, 1.5f, true, innerW, false, 0.5f});
  if (!description.empty()) {
    gap(6);
    const float descW = std::min(320.0f, innerW);  // max-width: 320px
    ImGui::SetCursorScreenPos(ImVec2(start.x + 24.0f + (innerW - descW) * 0.5f, ImGui::GetCursorScreenPos().y));
    text(description, TextStyle{13.0f, 400, t.textSecondary, 1.5f, true, descW, false, 0.5f});
  }
  if (action) {
    gap(6 + 10);  // gap + .empty-state__action margin-top
    const ImGuiID wKey = ImGui::GetID("action-w");
    const float w = window->StateStorage.GetFloat(wKey, 0.0f);
    ImGui::SetCursorScreenPos(ImVec2(start.x + 24.0f + (innerW - w) * 0.5f, ImGui::GetCursorScreenPos().y));
    ImGui::BeginGroup();
    action();
    ImGui::EndGroup();
    const float nw = ImGui::GetItemRectSize().x;
    if (std::fabs(nw - w) > 0.5f) {  // sub-pixel jitter must not re-trigger frames
      window->StateStorage.SetFloat(wKey, nw);
      requestRedraw();
    }
  }
  ImGui::EndGroup();
  const float bottom = ImGui::GetItemRectMax().y + 56.0f;
  split.SetCurrentChannel(window->DrawList, 0);
  const ImVec2 max(start.x + avail, bottom);
  window->DrawList->AddRectFilled(start, max, t.surfaceSunken, t.radiusLg);
  detail::drawDashedRoundedRect(window->DrawList, start, max, t.radiusLg, t.border, 1.0f, 3.0f, 3.0f);
  split.Merge(window->DrawList);
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, bottom - start.y));
}

}  // namespace shiba::ui
