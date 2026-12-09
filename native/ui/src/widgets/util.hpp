// Private helpers shared by the widget implementations.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <string_view>

namespace shiba::ui::detail {

// "Save##id" -> "Save".
std::string_view visibleLabel(std::string_view label);
ImU32 lerpColor(ImU32 a, ImU32 b, float t);

// A dashed rounded-rectangle outline (CSS `border: 1px dashed`).
void drawDashedRoundedRect(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 col, float thickness,
                           float dash, float gapLen);

// Popup window that draws its own raised glass panel (fades in over 140ms),
// with a transparent margin so the shadow fits inside the window. The window is
// placed so the *panel's* top-left lands on panelPos.
struct PanelStyle {
  float width = 200.0f;
  ImVec2 padding = ImVec2(4, 4);
  float rounding = 12.0f;
};
bool beginPanelPopup(const char* id, ImVec2 panelPos, const PanelStyle& style);
// The panel rectangle of the current panel popup.
ImRect currentPanelRect();
void endPanelPopup();

// A stable sub-id for per-widget animation state ("hover", "press", ...).
ImGuiID subId(ImGuiID id, const char* name);

// Hover/press transitions shared by the controls: hover 140ms, press 90ms,
// both eased; frames are requested only while they move.
struct Interaction {
  float hover = 0.0f;
  float press = 0.0f;
};
Interaction interaction(ImGuiID id, bool hovered, bool held);

// Pushes the popup's own alpha into colours (ImGui::GetStyle().Alpha).
ImU32 styleAlpha(ImU32 c);

}  // namespace shiba::ui::detail
