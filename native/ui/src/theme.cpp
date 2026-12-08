#include "shiba/ui/theme.hpp"

#include "shiba/ui/theme_scenes.hpp"

#include <algorithm>
#include <map>

namespace shiba::ui {
namespace {

Background diagonal(ImU32 a, ImU32 b) { return Background{GradientType::Linear, 135.0f, {0.5f, 0.5f}, {{a, 0.0f}, {b, 1.0f}}}; }

Background linear(float angle, std::initializer_list<std::pair<const char*, float>> stops) {
  Background bg{GradientType::Linear, angle, {0.5f, 0.5f}, {}};
  for (const auto& [c, p] : stops) bg.stops.push_back({hex(c), p / 100.0f});
  return bg;
}

Background radial(float cx, float cy, std::initializer_list<std::pair<const char*, float>> stops) {
  Background bg{GradientType::Radial, 0.0f, {cx / 100.0f, cy / 100.0f}, {}};
  for (const auto& [c, p] : stops) bg.stops.push_back({hex(c), p / 100.0f});
  return bg;
}

Gradient make(const char* id, const char* name, const char* s0, const char* s1, const char* contrast, ThemeKind kind,
              const char* decoration, const char* unlockedBy, const char* cardTint,
              std::optional<Background> backgroundCss = std::nullopt) {
  Gradient g;
  g.id = id;
  g.name = name;
  g.stops[0] = hex(s0);
  g.stops[1] = hex(s1);
  g.contrast = hex(contrast);
  g.kind = kind;
  g.decoration = decoration;
  g.unlockedBy = unlockedBy;
  g.hasBackgroundCss = backgroundCss.has_value();
  g.background = backgroundCss ? *backgroundCss : diagonal(g.stops[0], g.stops[1]);
  g.cardTint = hex(cardTint);
  return g;
}

std::vector<Gradient> buildThemes() {
  constexpr ThemeKind C = ThemeKind::Color;
  constexpr ThemeKind E = ThemeKind::Effect;
  std::vector<Gradient> t;
  // ---- colour themes (theme/themes/<id>.ts) ----
  t.push_back(make("indigo", "Indigo 💜", "#6366f1", "#8b5cf6", "#ffffff", C, "", "", "#e2defb"));
  t.push_back(make("ocean", "Ocean 🌊", "#06b6d4", "#3b82f6", "#ffffff", C, "", "", "#cbedf8"));
  t.push_back(make("sunset", "Sunset 🌅", "#f97316", "#ec4899", "#ffffff", C, "", "", "#fce0cd"));
  t.push_back(make("pink", "Pink 🌸", "#ec4899", "#be185d", "#ffffff", C, "", "", "#fbd0e4"));
  t.push_back(make("grape", "Grape 🍇", "#a855f7", "#6366f1", "#ffffff", C, "", "", "#e8d4f7"));
  t.push_back(make("gold", "Gold ✨", "#f59e0b", "#ef4444", "#ffffff", C, "", "", "#fbe3bd"));
  t.push_back(make("yellow", "Yellow 🍋", "#fde047", "#facc15", "#422006", C, "", "", "#fdf3c4"));
  t.push_back(make("green", "Green 🌿", "#22c55e", "#15803d", "#ffffff", C, "", "", "#cdeed9"));
  t.push_back(make("midnight", "Midnight 🌙", "#1e293b", "#4f46e5", "#ffffff", C, "", "", "#d3d8ec"));
  t.push_back(make("dark", "Dark 🖤", "#374151", "#111827", "#ffffff", C, "", "", "#d9dbe0"));
  t.push_back(make("white", "White 🤍", "#ffffff", "#dbe2ea", "#1f2937", C, "", "", "#ffffff"));
  t.push_back(make("rainbow", "Rainbow 🌈", "#ff5f6d", "#7b6bff", "#ffffff", C, "", "", "#f6e2f2",
                   linear(135, {{"#ff5f6d", 0}, {"#ffa751", 18}, {"#ffe259", 34}, {"#47e891", 52}, {"#35d0ff", 68},
                                {"#7b6bff", 85}, {"#ff6bd6", 100}})));
  // ---- effect themes (theme/themes/<id>.tsx); the animated scenes come in Wave C ----
  t.push_back(make("forest", "Forest 🌲", "#22c55e", "#0ea5e9", "#ffffff", E, "forest", "tasks-1", "#cdf0d9"));
  t.push_back(make("doge", "Doge 🐕", "#fde68a", "#fbbf24", "#4a2e00", E, "doge", "devtools-1h", "#fbe6a8"));
  t.push_back(make("sakura", "Sakura 🌸", "#fff4f8", "#f7b8d2", "#c81d63", E, "sakura", "timers-1", "#fcd3e4"));
  t.push_back(make("underwater", "Underwater 🐠", "#3ec6e0", "#062a44", "#ffffff", E, "underwater", "timerusage-50h", "#d3eef6"));
  t.push_back(make("snow", "Snow ❄️", "#1b2846", "#41608f", "#eaf2ff", E, "snow", "timerusage-10h", "#cfe0f5"));
  t.push_back(make("summer", "Summer 🏖️", "#7dd3fc", "#f7dd9e", "#7a2e0e", E, "summer", "timerusage-1h", "#fbe4ae",
                   linear(180, {{"#bae6fd", 0}, {"#7dd3fc", 30}, {"#38bdf8", 44}, {"#0ea5e9", 62}, {"#0369a1", 74},
                                {"#f2d08a", 76}, {"#f7dd9e", 100}})));
  t.push_back(make("hacker", "Hacker Mode 💻", "#020604", "#0c2a17", "#39ff88", E, "hacker", "devtools-250h", "#b8f0cd"));
  t.push_back(make("antigravity", "Antigravity ✨", "#150f36", "#4c1d95", "#ffffff", E, "antigravity", "", "#ece6fb"));
  t.push_back(make("aquarium", "Aquarium 🐠", "#4fc3d9", "#0a5a7a", "#ffffff", E, "aquarium", "", "#e0f4f8"));
  t.push_back(make("blizzard", "Blizzard 🌨️", "#0a1730", "#33517f", "#ffffff", E, "blizzard", "", "#e8eef8"));
  t.push_back(make("spaceinvaders", "Space Invaders 👾", "#05010f", "#0b1030", "#8affc1", E, "spaceinvaders", "games-1h", "#e2e6f5",
                   radial(50, 20, {{"#10123a", 0}, {"#05010f", 70}})));
  t.push_back(make("flappybird", "Flappy Bird 🐤", "#4ec0ca", "#ded894", "#0d3b2e", E, "flappybird", "games-10h", "#e6f6f2",
                   linear(180, {{"#4ec0ca", 0}, {"#7ad0d6", 70}, {"#ded894", 100}})));
  t.push_back(make("pacman", "Pac-Man 🟡", "#05010f", "#141a4d", "#ffe11a", E, "pacman", "games-25h", "#e5e7f6",
                   radial(50, 40, {{"#171f57", 0}, {"#05010f", 75}})));
  t.push_back(make("platformer", "Pixel Quest 🎮", "#7ec0ff", "#c8f0a0", "#112233", E, "platformer", "games-100h", "#eaf6ff",
                   linear(180, {{"#7ec0ff", 0}, {"#a9dcff", 60}, {"#d7f3b0", 100}})));
  t.push_back(make("tokyo", "Tokyo 🗼", "#ffa62b", "#17c8d6", "#ffffff", E, "tokyo", "", "#f7e4c9",
                   linear(180, {{"#040917", 0}, {"#071230", 30}, {"#0d2048", 52}, {"#14365f", 68}, {"#1c4a6d", 78},
                                {"#0b1428", 100}})));
  return t;
}

Tokens g_tokens;

void applyImGuiStyle(const Tokens& t) {
  ImGuiStyle& s = ImGui::GetStyle();
  s.WindowPadding = ImVec2(0, 0);
  s.WindowRounding = 0;
  s.WindowBorderSize = 0;
  s.ChildRounding = 0;
  s.ChildBorderSize = 0;
  s.PopupRounding = 10;           // .icon-select__menu / .user-chip__menu
  s.PopupBorderSize = 1;
  s.FramePadding = ImVec2(10, 8);  // .form-field input
  s.FrameRounding = t.radiusSm;
  s.FrameBorderSize = 1;
  s.ItemSpacing = ImVec2(0, 0);  // CSS-like: no implicit margins; use ui::gap() and SameLine(0, px)
  s.ItemInnerSpacing = ImVec2(6, 6);
  s.IndentSpacing = 16;
  s.ScrollbarSize = 10;           // ::-webkit-scrollbar { width: 10px }
  s.ScrollbarRounding = 999;
  s.ScrollbarPadding = 0;
  s.GrabMinSize = 24;
  s.GrabRounding = 999;
  s.TabRounding = t.radiusSm;
  s.SelectableTextAlign = ImVec2(0, 0.5f);
  s.DisabledAlpha = 0.5f;         // .btn:disabled { opacity: .5 }
  s.AntiAliasedLines = true;
  s.AntiAliasedFill = true;

  auto c = [](ImU32 col) { return ImGui::ColorConvertU32ToFloat4(col); };
  ImVec4* k = s.Colors;
  k[ImGuiCol_Text] = c(t.textPrimary);
  k[ImGuiCol_TextDisabled] = c(t.textTertiary);
  k[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_PopupBg] = c(t.surface);
  k[ImGuiCol_Border] = c(t.border);
  k[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_FrameBg] = c(t.surface);
  k[ImGuiCol_FrameBgHovered] = c(t.surface);
  k[ImGuiCol_FrameBgActive] = c(t.surface);
  k[ImGuiCol_TitleBg] = c(t.surface);
  k[ImGuiCol_TitleBgActive] = c(t.surface);
  k[ImGuiCol_TitleBgCollapsed] = c(t.surface);
  k[ImGuiCol_MenuBarBg] = c(t.surface);
  k[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ScrollbarGrab] = c(t.border);
  k[ImGuiCol_ScrollbarGrabHovered] = c(mix(t.border, IM_COL32_BLACK, 0.9f));
  k[ImGuiCol_ScrollbarGrabActive] = c(mix(t.border, IM_COL32_BLACK, 0.85f));
  k[ImGuiCol_CheckMark] = c(t.accent);
  k[ImGuiCol_SliderGrab] = c(t.accent);
  k[ImGuiCol_SliderGrabActive] = c(t.accent2);
  k[ImGuiCol_Button] = c(t.surface);
  k[ImGuiCol_ButtonHovered] = c(t.surfaceHover);
  k[ImGuiCol_ButtonActive] = c(t.surfaceActive);
  k[ImGuiCol_Header] = c(t.surfaceActive);
  k[ImGuiCol_HeaderHovered] = c(t.surfaceHover);
  k[ImGuiCol_HeaderActive] = c(t.surfaceActive);
  k[ImGuiCol_Separator] = c(t.border);
  k[ImGuiCol_SeparatorHovered] = c(t.accent);
  k[ImGuiCol_SeparatorActive] = c(t.accent);
  k[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ResizeGripHovered] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ResizeGripActive] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_Tab] = c(t.surfaceSunken);
  k[ImGuiCol_TabHovered] = c(t.surfaceHover);
  k[ImGuiCol_TabSelected] = c(t.surface);
  k[ImGuiCol_PlotLines] = c(t.accent);
  k[ImGuiCol_PlotHistogram] = c(t.accent);
  k[ImGuiCol_TableHeaderBg] = c(t.surfaceSunken);
  k[ImGuiCol_TableBorderStrong] = c(t.border);
  k[ImGuiCol_TableBorderLight] = c(t.border);
  k[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_TableRowBgAlt] = c(withAlpha(t.surfaceSunken, 0.5f));
  k[ImGuiCol_TextSelectedBg] = c(setAlpha(t.accent, 0.28f));
  k[ImGuiCol_DragDropTarget] = c(t.accent);
  k[ImGuiCol_NavCursor] = c(setAlpha(t.accent, 0.5f));
  k[ImGuiCol_NavWindowingHighlight] = c(t.accent);
  k[ImGuiCol_NavWindowingDimBg] = c(rgba(15, 15, 20, 0.28f));
  k[ImGuiCol_ModalWindowDimBg] = c(rgba(15, 15, 20, 0.28f));  // .modal-overlay
}

}  // namespace

const std::vector<Gradient>& gradients() {
  static const std::vector<Gradient> themes = buildThemes();
  return themes;
}

std::vector<const Gradient*> colorGradients() {
  std::vector<const Gradient*> out;
  for (const auto& g : gradients())
    if (g.kind == ThemeKind::Color) out.push_back(&g);
  return out;
}

std::vector<const Gradient*> effectGradients() {
  std::vector<const Gradient*> out;
  for (const auto& g : gradients())
    if (g.kind == ThemeKind::Effect) out.push_back(&g);
  return out;
}

std::string resolveGradientId(std::string_view id) {
  // Rose was dropped for being a near-duplicate of Sunset.
  static const std::map<std::string, std::string, std::less<>> retired = {{"rose", "sunset"}};
  auto it = retired.find(id);
  return it != retired.end() ? it->second : std::string(id);
}

const Gradient& getGradient(std::string_view id) {
  const std::string resolved = resolveGradientId(id);
  for (const auto& g : gradients())
    if (g.id == resolved) return g;
  return gradients().front();
}

bool isGradientUnlocked(const Gradient& g, const std::set<std::string>& unlocked) {
  return g.unlockedBy.empty() || unlocked.count(g.unlockedBy) > 0;
}

void applyTheme(const Gradient& g, const std::optional<std::string>& textColor) {
  Tokens t;
  t.gradient = &g;
  t.border = hex("#e5e5e8");
  t.textSecondary = hex("#4b4b54");
  t.textTertiary = hex("#75757e");
  t.danger = hex("#e5484d");
  t.success = hex("#17a374");
  t.onBgTextShadow = Shadow{1.0f, 3.0f, rgba(0, 0, 0, 0.35f)};
  t.shadowSm = Shadow{1.0f, 2.0f, rgba(15, 15, 20, 0.05f)};
  t.shadowMd = Shadow{6.0f, 20.0f, rgba(15, 15, 20, 0.08f)};
  t.accent = g.stops[0];
  t.accent2 = g.stops[1];
  t.accentContrast = g.contrast;
  t.bg = mix(g.stops[1], IM_COL32_BLACK, 0.92f);
  t.surface = g.cardTint;
  t.surfaceSunken = mix(g.cardTint, IM_COL32_BLACK, 0.97f);
  t.surfaceHover = mix(g.cardTint, IM_COL32_BLACK, 0.94f);
  t.surfaceActive = mix(g.cardTint, IM_COL32_BLACK, 0.90f);
  t.cardBorder = mix(t.surface, IM_COL32_BLACK, 0.75f);
  const bool customText = textColor.has_value() && !textColor->empty();
  t.textPrimary = customText ? hex(*textColor) : hex("#17171a");
  t.onBgText = customText ? hex(*textColor) : g.contrast;
  g_tokens = t;
  if (ImGui::GetCurrentContext() != nullptr) applyImGuiStyle(g_tokens);
}

const Tokens& tokens() {
  if (g_tokens.gradient == nullptr) applyTheme(getGradient(kDefaultGradientId), std::nullopt);
  return g_tokens;
}

void drawAppBackground(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  const Tokens& t = tokens();
  dl->AddRectFilled(min, max, t.bg);
  drawBackground(dl, min, max, t.gradient->background);
  dl->AddRectFilled(min, max, rgba(0, 0, 0, 0.08f));
  // DecorationOverlay: fixed, full window, z-index -1, pointer-events none: over
  // the body gradient, under everything else (the opaque sidebar included).
  drawActiveThemeScene(dl, min, max);
}

void drawSidebarBackground(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  const Tokens& t = tokens();
  drawBackground(dl, min, max, t.gradient->background);
  dl->AddRectFilled(min, max, rgba(0, 0, 0, 0.32f));
}

void fillAccentGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImDrawFlags flags) {
  const Tokens& t = tokens();
  fillRoundedGradient(dl, min, max, rounding, 135.0f, t.accent, t.accent2, flags);
}

}  // namespace shiba::ui
