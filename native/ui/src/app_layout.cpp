#include "shiba/ui/app_layout.hpp"

#include <imgui_internal.h>

#include <cstring>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/floating_widgets.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "shiba/ui/widgets/page_header.hpp"
#include "shiba/ui/widgets/sidebar.hpp"
#include "shiba/ui/widgets/toasts.hpp"

namespace shiba::ui {
namespace {

ImRect g_dragRect;
bool g_anyPopupOpen = false;
ImVector<ImRect> g_noDrag;

constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBackground;

}  // namespace

void drawAppLayout() {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImVec2 size = vp->Size;
  AppContext& ctx = app();
  drawBackdrop(ImGui::GetBackgroundDrawList(), vp->Pos, ImVec2(vp->Pos.x + size.x, vp->Pos.y + size.y));

  const bool showSidebar = !ctx.sidebarCollapsed && !ctx.wallpaperOnly;
  // The sidebar is attached at x = 0; the content column starts after it. The
  // whole sidebar column is the drag region (minus its controls, see markNoDrag).
  const float left = showSidebar ? kSidebarColumn : 0.0f;
  g_dragRect = showSidebar ? ImRect(0, 0, kSidebarColumn, size.y) : ImRect();
  g_noDrag.resize(0);
  if (showSidebar) sidebar(size.y);

  if (!ctx.wallpaperOnly) {
    // Content: padding 32px 40px. With the sidebar hidden the content starts
    // below the 52pt toolbar band, clear of the traffic lights and the
    // show-sidebar button.
    const float padLeft = 40.0f;
    const float padTop = showSidebar ? 32.0f : 60.0f;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + left + padLeft - 40.0f, vp->Pos.y));
    ImGui::SetNextWindowSize(ImVec2(size.x - left - padLeft + 40.0f, size.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(40.0f, padTop));
    ImGui::Begin("##content", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    // The wallpaper toggle (below) floats over the top-right corner on Home: keep
    // the page header's actions (the live clock) clear of it. The pill's left edge
    // is 50px from the window edge, the content's right edge 40px: 10px overlap
    // plus a 10px gap.
    setPageHeaderTrailingInset(currentRoute().path == "/" ? 20.0f : 0.0f);
    drawCurrentScreen();
    setPageHeaderTrailingInset(0.0f);
    ImGui::End();
  }

  // Floating pill to re-open the sidebar; clears the macOS traffic lights.
  if (ctx.sidebarCollapsed && !ctx.wallpaperOnly) {
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 88.0f - 24.0f, vp->Pos.y + 12.0f - 24.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 24));  // room for the glass shadow
    ImGui::Begin("##sidebar-show", nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(ImVec2(vp->Pos.x + 88.0f, vp->Pos.y + 12.0f));
    IconButtonOptions o;
    o.size = 28.0f;
    o.width = 32.0f;
    o.iconSize = 16.0f;
    o.rounding = 6.0f;
    o.bordered = true;
    o.tooltip = "Show sidebar";
    ImGui::PushID("show");
    if (iconButton("##show-sidebar", IconId::Sidebar, o)) {
      ctx.sidebarCollapsed = false;
      requestRedraw();
    }
    ImGui::PopID();
    ImGui::End();
  }

  // The wallpaper toggle belongs to Home only, and stays while wallpaper mode is on.
  // A flat bordered pill at rest .6 opacity (.2 in wallpaper mode), 1 on hover (160ms).
  if (currentRoute().path == "/" || ctx.wallpaperOnly) {
    const ImVec2 pos(vp->Pos.x + size.x - 16.0f - 32.0f, vp->Pos.y + 14.0f);
    ImGui::SetNextWindowPos(ImVec2(pos.x - 24, pos.y - 24));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 24));
    ImGui::Begin("##wallpaper-toggle", nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(pos);
    const ImGuiID id = ImGui::GetID("##wallpaper");
    const bool hovered = ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + 32, pos.y + 28), false);
    const float rest = ctx.wallpaperOnly ? 0.2f : 0.6f;
    const float a = rest + (1.0f - rest) * tween(id, hovered ? 1.0f : 0.0f, 160, Ease::Ease);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
    IconButtonOptions o;
    o.size = 28.0f;
    o.width = 32.0f;
    o.iconSize = 16.0f;
    o.rounding = 6.0f;
    o.bordered = true;
    o.tooltip = ctx.wallpaperOnly ? "Show the interface" : "Hide the interface and just watch the background";
    if (iconButton("##wallpaper", ctx.wallpaperOnly ? IconId::Eye : IconId::EyeOff, o)) {
      ctx.wallpaperOnly = !ctx.wallpaperOnly;
      requestRedraw();
    }
    ImGui::PopStyleVar();
    ImGui::End();
  }

  if (!ctx.wallpaperOnly) drawFloatingWidgets();
  drawToasts();
  g_anyPopupOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
}

void markNoDrag() { g_noDrag.push_back(ImGui::GetCurrentContext()->LastItemData.Rect); }

bool isWindowDragPoint(float x, float y) {
  const ImVec2 p(x, y);
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (g == nullptr || g_anyPopupOpen || !g_dragRect.Contains(p)) return false;
  for (const ImRect& r : g_noDrag)
    if (r.Contains(p)) return false;
  // Only the sidebar panel itself drags: not a floating widget, toast or modal
  // drawn over it. The topmost root window under the point, as of last frame.
  for (int i = g->Windows.Size - 1; i >= 0; --i) {
    const ImGuiWindow* w = g->Windows[i];
    if (!w->WasActive || w->Hidden || (w->Flags & (ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_NoMouseInputs)) != 0) continue;
    if (!w->OuterRectClipped.Contains(p)) continue;
    return std::strcmp(w->Name, "##sidebar") == 0;
  }
  return false;
}

}  // namespace shiba::ui
