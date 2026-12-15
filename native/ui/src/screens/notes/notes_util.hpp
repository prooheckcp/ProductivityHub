// Small layout helpers shared by the notes screen files.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <string>

#include "shiba/ui/widgets.hpp"

namespace shiba::ui::notes {

// Drag-and-drop payload types (the TS dataTransfer "note:<id>" / "file:<id>" / "block:<id>").
inline constexpr const char* kNotePayload = "SHIBA_NOTE";
inline constexpr const char* kFilePayload = "SHIBA_NOTE_FILE";
inline constexpr const char* kBlockPayload = "SHIBA_NOTE_BLOCK";

// CSS :hover for a box drawn by hand (child windows count as inside).
inline bool hoverRect(ImVec2 a, ImVec2 b) {
  return ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(a, b, false);
}
// Same, but still true while another item is held (for click-to-select on press).
inline bool pointerIn(ImVec2 a, ImVec2 b) {
  return ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
         ImGui::IsMouseHoveringRect(a, b, false);
}

// Runs `fn` with the available width clamped to `width` from the cursor, for
// widgets that take "all available width".
template <class F>
void withWidth(float width, F&& fn) {
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  const float savedC = w->ContentRegionRect.Max.x, savedW = w->WorkRect.Max.x;
  const float maxX = w->DC.CursorPos.x + width;
  w->ContentRegionRect.Max.x = maxX;
  w->WorkRect.Max.x = maxX;
  fn();
  w->ContentRegionRect.Max.x = savedC;
  w->WorkRect.Max.x = savedW;
}

inline std::string payloadString(const ImGuiPayload* p) {
  return std::string(static_cast<const char*>(p->Data), static_cast<size_t>(p->DataSize));
}

// The `.note-list__row-action` / small icon button: `size` box, radius 6 (radiusXs),
// a neutral pressed-fill pill on hover (rows already show fillHover under it). `alpha` fades it (opacity 0 until the row is hovered).
// Returns true when clicked. Invisible (alpha ~0) buttons still take clicks, as in CSS.
inline bool smallIconButton(const char* id, ImVec2 pos, float size, IconId icon, float iconSize, float alpha,
                            ImU32 color = 0, ImU32 hoverColor = 0, float rounding = 6.0f, ImU32 hoverBg = 0) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::SetCursorScreenPos(pos);
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (hov && alpha > 0.01f)
    dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size), withAlpha(hoverBg ? hoverBg : t.fillPressed, alpha),
                      rounding);
  const ImU32 c = hov ? (hoverColor ? hoverColor : t.textPrimary) : (color ? color : t.textTertiary);
  if (alpha > 0.01f)
    drawIcon(dl, icon, ImVec2(pos.x + (size - iconSize) * 0.5f, pos.y + (size - iconSize) * 0.5f), iconSize,
             withAlpha(c, alpha));
  return clicked;
}

}  // namespace shiba::ui::notes
