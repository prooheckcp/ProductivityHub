#include "shiba/ui/widgets/card.hpp"

#include <algorithm>
#include <vector>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

struct CardFrame {
  ImGuiID id;
  CardOptions o;
  ImVec2 start;
  float width;
  float lift;
  ImDrawListSplitter splitter;
  float savedContentMaxX;
  float savedWorkMaxX;
};
std::vector<CardFrame> g_stack;

}  // namespace

ImGuiID beginCard(const char* idStr, const CardOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID id = window->GetID(idStr);
  ImGui::PushID(idStr);
  CardFrame f{};
  f.id = id;
  f.o = o;
  f.start = window->DC.CursorPos;
  f.width = o.width > 0 ? o.width : std::max(1.0f, ImGui::GetContentRegionAvail().x);
  // Hover is decided from last frame's rectangle, so the content can move with the lift.
  const bool wasHovered = window->StateStorage.GetBool(id, false);
  f.lift = o.lift ? tween(id + 7, wasHovered ? -4.0f : 0.0f, 180, Ease::Spring) : 0.0f;
  f.savedContentMaxX = window->ContentRegionRect.Max.x;
  f.savedWorkMaxX = window->WorkRect.Max.x;
  g_stack.push_back(std::move(f));
  CardFrame& cf = g_stack.back();
  cf.splitter.Split(window->DrawList, 2);
  cf.splitter.SetCurrentChannel(window->DrawList, 1);
  const float innerMaxX = cf.start.x + cf.width - o.padding.x;
  window->ContentRegionRect.Max.x = innerMaxX;
  window->WorkRect.Max.x = innerMaxX;
  ImGui::BeginGroup();
  ImGui::SetCursorScreenPos(ImVec2(cf.start.x + o.padding.x, cf.start.y + o.padding.y + cf.lift));
  ImGui::BeginGroup();
  return id;
}

bool endCard() {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  CardFrame& f = g_stack.back();
  ImGui::EndGroup();
  const ImVec2 innerMax = ImGui::GetItemRectMax();
  const float height = std::max(f.o.minHeight, innerMax.y - f.lift + f.o.padding.y - f.start.y);
  const ImRect card(f.start, ImVec2(f.start.x + f.width, f.start.y + height));
  window->ContentRegionRect.Max.x = f.savedContentMaxX;
  window->WorkRect.Max.x = f.savedWorkMaxX;

  // Background goes under the content that was drawn first.
  f.splitter.SetCurrentChannel(window->DrawList, 0);
  const Tokens& t = tokens();
  const float rounding = f.o.rounding > 0 ? f.o.rounding : t.radiusLg;
  const ImVec2 min(card.Min.x, card.Min.y + f.lift), max(card.Max.x, card.Max.y + f.lift);
  const float liftT = f.o.lift ? -f.lift / 4.0f : 0.0f;
  drawShadow(window->DrawList, min, max, rounding, t.shadowSm);
  if (liftT > 0) {
    Shadow md = t.shadowMd;
    md.color = withAlpha(md.color, liftT);
    drawShadow(window->DrawList, min, max, rounding, md);
  }
  const ImU32 bg = f.o.background ? f.o.background : t.surface;
  window->DrawList->AddRectFilled(min, max, bg, rounding);
  window->DrawList->AddRect(min, max, mix(bg, IM_COL32_BLACK, 0.75f), rounding, 1.0f);
  f.splitter.Merge(window->DrawList);

  // Reserve the card's box in the outer group, then hit-test it.
  ImGui::SetCursorScreenPos(card.Min);
  ImGui::Dummy(card.GetSize());
  ImGui::EndGroup();
  ImGui::PopID();
  const ImGuiID id = f.id;
  g_stack.pop_back();
  const bool hovered = ImGui::IsMouseHoveringRect(card.Min, card.Max) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
  if (window->StateStorage.GetBool(id, false) != hovered) {
    window->StateStorage.SetBool(id, hovered);
    requestRedraw();
  }
  return hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemActive();
}

}  // namespace shiba::ui
