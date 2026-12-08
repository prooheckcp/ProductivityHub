#include "shiba/ui/widgets/page_header.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

void pageHeader(const std::string& title, const std::string& subtitle, const std::function<void()>& actions) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  const Tokens& t = tokens();
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  ImGui::PushID("##page-header");
  const ImGuiID widthKey = ImGui::GetID("actions-w");
  const float actionsW = actions ? window->StateStorage.GetFloat(widthKey, 0.0f) : 0.0f;
  const float leftW = std::max(40.0f, avail - (actions ? actionsW + 16.0f : 0.0f));  // gap: 16px

  ImGui::BeginGroup();
  // h1: 22px / 650, --on-bg-text with --on-bg-text-shadow (letter-spacing -0.015em not reproduced).
  text(title, TextStyle{22.0f, 650, t.onBgText, 1.5f, true, leftW, false, 0.0f, true});
  if (!subtitle.empty()) {
    gap(4);
    TextStyle sub{13.5f, 400, t.onBgText, 1.5f, true, leftW, false, 0.0f, true};
    sub.opacity = 0.75f;
    text(subtitle, sub);
  }
  ImGui::EndGroup();
  float bottom = ImGui::GetItemRectMax().y;

  if (actions) {
    ImGui::SetCursorScreenPos(ImVec2(start.x + avail - actionsW, start.y));
    ImGui::BeginGroup();
    actions();
    ImGui::EndGroup();
    const float w = ImGui::GetItemRectSize().x;
    if (std::fabs(w - actionsW) > 0.5f) {  // sub-pixel jitter must not re-trigger frames
      window->StateStorage.SetFloat(widthKey, w);
      requestRedraw();
    }
    bottom = std::max(bottom, ImGui::GetItemRectMax().y);
  }
  ImGui::PopID();
  // margin-bottom: 28px
  ImGui::SetCursorScreenPos(ImVec2(start.x, bottom));
  ImGui::Dummy(ImVec2(avail, 28.0f));
}

}  // namespace shiba::ui
