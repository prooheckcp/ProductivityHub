#include "debug_panel.hpp"

#include <imgui.h>

#include <string>
#include <vector>

#include "shiba/ui/app_context.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/toasts.hpp"

namespace shiba::ui {
namespace {
bool g_visible = false;
}

void setDebugPanelVisible(bool visible) { g_visible = visible; }

void drawDebugPanel() {
  if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
    g_visible = !g_visible;
    requestRedraw();
  }
  if (!g_visible) return;
  AppContext& ctx = app();
  const Tokens& t = tokens();
  ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->Size.x - 300, 60), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(ImVec2(280, 0), ImGuiCond_FirstUseEver);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 10));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 6));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 3));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, t.surface);
  ImGui::PushStyleColor(ImGuiCol_TitleBg, t.surfaceActive);
  ImGui::PushStyleColor(ImGuiCol_TitleBgActive, t.surfaceActive);
  if (ImGui::Begin("Dev panel (F12)", &g_visible, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
    const AppSettings& s = ctx.settings();
    if (ImGui::BeginCombo("Theme", getGradient(s.backgroundGradient).id.c_str())) {
      for (const auto& g : gradients())
        if (ImGui::Selectable(g.id.c_str(), g.id == s.backgroundGradient)) ctx.setBackgroundGradient(g.id);
      ImGui::EndCombo();
    }
    static const char* kFonts[] = {"system", "serif", "rounded", "mono", "comic", "arial"};
    int font = static_cast<int>(s.font);
    if (ImGui::Combo("Font", &font, kFonts, 6)) ctx.setFont(static_cast<FontChoice>(font));
    std::vector<std::string> langs = {"system"};
    for (const auto& l : languages()) langs.push_back(l.code);
    const std::string cur = s.language ? *s.language : "system";
    if (ImGui::BeginCombo("Language", cur.c_str())) {
      for (const auto& l : langs)
        if (ImGui::Selectable(l.c_str(), l == cur))
          ctx.setLanguage(l == "system" ? std::nullopt : std::optional<std::string>(l));
      ImGui::EndCombo();
    }
    if (ImGui::BeginCombo("Route", currentRoute().path.c_str())) {
      for (const auto& r : routeTable())
        if (std::string(r.pattern).find(':') == std::string::npos && ImGui::Selectable(r.pattern)) navigate(r.pattern);
      if (ImGui::Selectable("/dev/widgets")) navigate("/dev/widgets");
      ImGui::EndCombo();
    }
    ImGui::Checkbox("Sidebar collapsed", &ctx.sidebarCollapsed);
    ImGui::Checkbox("Wallpaper only", &ctx.wallpaperOnly);
    if (ImGui::Button("Toast")) showToast("Saved your changes", "success");
    ImGui::SameLine();
    if (ImGui::Button("Error toast")) showToast("Could not reach the server. Retrying in a minute.", "error");
    ImGui::Text("%.1f fps-equivalent, %d vtx", ImGui::GetIO().Framerate, ImGui::GetIO().MetricsRenderVertices);
  }
  ImGui::End();
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar(5);
}

}  // namespace shiba::ui
