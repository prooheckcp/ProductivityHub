#include "shiba/ui/app_layout.hpp"

#include <imgui_internal.h>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/floating_widgets.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "shiba/ui/widgets/sidebar.hpp"
#include "shiba/ui/widgets/toasts.hpp"

namespace shiba::ui {
namespace {

ImRect g_dragRect;
bool g_anyItemHovered = false;

constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBackground;

}  // namespace

void drawAppLayout() {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImVec2 size = vp->Size;
  AppContext& ctx = app();
  drawAppBackground(ImGui::GetBackgroundDrawList(), vp->Pos, ImVec2(vp->Pos.x + size.x, vp->Pos.y + size.y));
  // (DecorationOverlay: animated scenes arrive with the effect themes, Wave C.)

  const bool showSidebar = !ctx.sidebarCollapsed && !ctx.wallpaperOnly;
  const float left = showSidebar ? kSidebarWidth : 0.0f;
  g_dragRect = showSidebar ? ImRect(0, 0, kSidebarWidth, size.y) : ImRect();
  if (showSidebar) sidebar(size.y);

  if (!ctx.wallpaperOnly) {
    // .app-layout__content: flex 1, overflow-y auto, padding 32px 40px.
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + left, vp->Pos.y));
    ImGui::SetNextWindowSize(ImVec2(size.x - left, size.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(40.0f, 32.0f));
    ImGui::Begin("##content", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    drawCurrentScreen();
    ImGui::End();
  }

  // Floating pill to re-open the sidebar; clears the macOS traffic lights.
  if (ctx.sidebarCollapsed && !ctx.wallpaperOnly) {
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 82.0f, vp->Pos.y + 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    ImGui::Begin("##sidebar-show", nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(ImVec2(vp->Pos.x + 82.0f, vp->Pos.y + 14.0f));
    IconButtonOptions o;
    o.size = 30.0f;
    o.width = 34.0f;
    o.iconSize = 18.0f;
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
  if (currentRoute().path == "/" || ctx.wallpaperOnly) {
    const ImVec2 pos(vp->Pos.x + size.x - 16.0f - 32.0f, vp->Pos.y + 14.0f);
    ImGui::SetNextWindowPos(ImVec2(pos.x - 4, pos.y - 4));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    ImGui::Begin("##wallpaper-toggle", nullptr, kFixed | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(pos);
    const ImGuiID id = ImGui::GetID("##wallpaper");
    const bool hovered = ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + 32, pos.y + 30), false);
    // opacity .55 (.16 in wallpaper mode) rising to 1 on hover, 140ms.
    const float rest = ctx.wallpaperOnly ? 0.16f : 0.55f;
    const float a = rest + (1.0f - rest) * tween(id, hovered ? 1.0f : 0.0f, 140, Ease::Ease);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
    IconButtonOptions o;
    o.size = 30.0f;
    o.width = 32.0f;
    o.iconSize = 16.0f;
    o.bordered = !ctx.wallpaperOnly || hovered;
    o.color = ctx.wallpaperOnly && !hovered ? tokens().onBgText : 0;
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
  g_anyItemHovered = ImGui::IsAnyItemHovered() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
}

bool isWindowDragPoint(float x, float y) { return g_dragRect.Contains(ImVec2(x, y)) && !g_anyItemHovered; }

}  // namespace shiba::ui
