#include "shiba/ui/widgets/floating_widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <vector>

namespace shiba::ui {
namespace {

struct Widget {
  std::string id;
  int order;
  std::function<bool()> draw;
};
std::vector<Widget> g_widgets;

}  // namespace

void addFloatingWidget(const std::string& id, int order, std::function<bool()> draw) {
  removeFloatingWidget(id);
  g_widgets.push_back(Widget{id, order, std::move(draw)});
  std::stable_sort(g_widgets.begin(), g_widgets.end(), [](const Widget& a, const Widget& b) { return a.order < b.order; });
}

void removeFloatingWidget(const std::string& id) {
  g_widgets.erase(std::remove_if(g_widgets.begin(), g_widgets.end(), [&](const Widget& w) { return w.id == id; }),
                  g_widgets.end());
}

void drawFloatingWidgets() {
  // .floating-widgets: fixed, right 24px, bottom 24px, column-reverse,
  // align-items flex-end, gap 12px. Each widget is its own auto-sized window
  // stacked upward from the corner.
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  float bottom = vp->Pos.y + vp->Size.y - 24.0f;
  const float right = vp->Pos.x + vp->Size.x - 24.0f;
  for (const Widget& w : g_widgets) {
    ImGui::SetNextWindowPos(ImVec2(right, bottom), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const std::string name = "##floating-" + w.id;
    ImGui::Begin(name.c_str(), nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    const bool drew = w.draw ? w.draw() : false;
    const float h = ImGui::GetWindowSize().y;
    ImGui::End();
    if (drew && h > 0.5f) bottom -= h + 12.0f;
  }
}

}  // namespace shiba::ui
