// Theme tokens: a port of theme/themes/*.ts (the gradients), ThemeContext.tsx's
// applyToDocument() (how each CSS variable is derived from the selected theme)
// and styles/global.css (the fixed variables).
#pragma once

#include <imgui.h>

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "shiba/ui/draw.hpp"

namespace shiba::ui {

enum class ThemeKind { Color, Effect };

// theme/themes/types.ts `Gradient`, minus the React decoration component.
struct Gradient {
  std::string id;
  std::string name;
  ImU32 stops[2];              // also the accent pair (--accent, --accent-2)
  ImU32 contrast;              // text/icon colour that reads on the gradient
  ThemeKind kind;
  std::string decoration;      // "" for colour themes; animated scene id otherwise (Wave C)
  std::string unlockedBy;      // achievement id, "" when free
  Background background;       // backgroundCss, or linear-gradient(135deg, stops)
  bool hasBackgroundCss;       // true when `background` came from backgroundCss
  ImU32 cardTint;              // --surface
};

inline constexpr const char* kDefaultGradientId = "indigo";

// THEMES in theme/themes/index.ts order: 12 colour themes then 15 effect themes.
const std::vector<Gradient>& gradients();
std::vector<const Gradient*> colorGradients();
std::vector<const Gradient*> effectGradients();
// RETIRED_THEME_IDS: a removed theme resolves to its successor.
std::string resolveGradientId(std::string_view id);
// The gradient for an id (through the retirement map), or the first theme.
const Gradient& getGradient(std::string_view id);
bool isGradientUnlocked(const Gradient& g, const std::set<std::string>& unlockedAchievementIds);

// The CSS variables, resolved for the current theme.
struct Tokens {
  const Gradient* gradient = nullptr;
  // global.css + LIGHT_CHROME
  ImU32 border;            // --border #e5e5e8
  ImU32 textPrimary;       // --text-primary (textColor ?? #17171a)
  ImU32 textSecondary;     // --text-secondary #4b4b54
  ImU32 textTertiary;      // --text-tertiary #75757e
  ImU32 onBgText;          // --on-bg-text (textColor ?? gradient.contrast)
  Shadow onBgTextShadow;   // --on-bg-text-shadow 0 1px 3px rgba(0,0,0,.35)
  ImU32 danger;            // --danger #e5484d
  ImU32 success;           // --success #17a374
  // from the gradient
  ImU32 accent;            // stops[0]
  ImU32 accent2;           // stops[1]
  ImU32 accentContrast;    // contrast
  ImU32 bg;                // color-mix(stops[1] 92%, black)
  ImU32 surface;           // cardTint
  ImU32 surfaceSunken;     // color-mix(cardTint 97%, black)
  ImU32 surfaceHover;      // color-mix(cardTint 94%, black)
  ImU32 surfaceActive;     // color-mix(cardTint 90%, black)
  ImU32 cardBorder;        // Card.css: color-mix(surface 75%, black)
  // radii and shadows
  float radiusSm = 8.0f;
  float radiusMd = 12.0f;
  float radiusLg = 18.0f;
  Shadow shadowSm;         // 0 1px 2px rgba(15,15,20,.05)
  Shadow shadowMd;         // 0 6px 20px rgba(15,15,20,.08)
};

// Recomputes the tokens and the ImGui style for a theme (and the optional
// custom text colour from AppSettings.textColor, "#rrggbb").
void applyTheme(const Gradient& g, const std::optional<std::string>& textColor);
const Tokens& tokens();

// body { background: var(--bg-gradient), var(--bg) } over the whole window:
// the theme gradient with an 8% black wash.
void drawAppBackground(ImDrawList* dl, ImVec2 min, ImVec2 max);
// .sidebar background: the undarkened gradient over the sidebar box, plus the
// 32% black scrim.
void drawSidebarBackground(ImDrawList* dl, ImVec2 min, ImVec2 max);
// --accent-gradient: linear-gradient(135deg, accent, accent-2) in a rounded box.
void fillAccentGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImDrawFlags flags = 0);

}  // namespace shiba::ui
