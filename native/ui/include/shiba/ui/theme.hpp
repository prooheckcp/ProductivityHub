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
#include "shiba/ui/text.hpp"

namespace shiba::ui {

enum class ThemeKind { Color, Effect };

// Whether a theme gets the light or the dark interface. Auto (colour themes)
// decides from the perceived luminance of the gradient stops; Light / Dark are
// explicit choices (every animated theme, and colour themes where the luminance
// rule picks wrong). See themeIsLight() and the table in DESIGN.md.
enum class ThemeTone { Auto, Light, Dark };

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
  ThemeTone tone = ThemeTone::Auto;  // light or dark interface (themeIsLight)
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
// True when the theme gets the light interface: its explicit `tone`, or for
// Auto the mean relative luminance of its two stops above 0.5.
bool themeIsLight(const Gradient& g);

// Spacing scale (DESIGN.md "Spacing"): use these instead of literal gaps.
namespace space {
inline constexpr float x0_5 = 2.0f;
inline constexpr float x1 = 4.0f;
inline constexpr float x1_5 = 6.0f;
inline constexpr float x2 = 8.0f;
inline constexpr float x3 = 12.0f;
inline constexpr float x4 = 16.0f;
inline constexpr float x5 = 20.0f;
inline constexpr float x6 = 24.0f;
inline constexpr float x8 = 32.0f;
inline constexpr float x10 = 40.0f;
}  // namespace space

// The type scale (DESIGN.md "Typography"). Colours are resolved for the theme;
// copy a style and adjust (wrap, align, colour) rather than inventing sizes.
struct TypeScale {
  TextStyle display;     // 34/700, -0.8px, tabular: hero timers and big numbers
  TextStyle title;       // 28/700, -0.5px: page title (pageHeader uses it on the background)
  TextStyle heading;     // 15.5/600, -0.15px: section / card titles
  TextStyle subheading;  // 13.5/600: list-row titles, emphasised labels
  TextStyle body;        // 13.5/400: running text
  TextStyle bodyStrong;  // 13.5/550
  TextStyle secondary;   // 13/400, textSecondary: descriptions, meta
  TextStyle caption;     // 12/400, textTertiary: timestamps, hints
  TextStyle label;       // 11/600, +0.66px, UPPERCASE, textTertiary: small-caps section labels
  TextStyle stat;        // 22/650, -0.3px, tabular: stat tiles
  TextStyle statSmall;   // 15/600, tabular: inline numbers, durations in rows
  TextStyle button;      // 13/550: control labels
};

// The CSS variables, resolved for the current theme.
struct Tokens {
  const Gradient* gradient = nullptr;
  // global.css + LIGHT_CHROME
  ImU32 border;            // hairline for controls and dividers (translucent: works on glass)
  ImU32 textPrimary;       // primary text on glass (textColor setting overrides)
  ImU32 textSecondary;     // secondary text
  ImU32 textTertiary;      // muted text, placeholders, labels
  ImU32 onBgText;          // --on-bg-text (textColor ?? gradient.contrast): text straight on the wallpaper
  Shadow onBgTextShadow;   // --on-bg-text-shadow 0 1px 3px rgba(0,0,0,.35)
  ImU32 danger;
  ImU32 success;
  // from the gradient. `accent`/`accent2`/`accentContrast` are the *UI* accent:
  // the theme's stops, except where those would not read on glass (near-white or
  // near-black stops), which use the theme's contrast colour instead. The raw
  // stops stay in gradient->stops.
  ImU32 accent;
  ImU32 accent2;
  ImU32 accentContrast;    // text/icons on an accent fill
  ImU32 bg;                // color-mix(stops[1] 92%, black)
  // Opaque surfaces, for code that is not glass yet (and ImGui popups).
  ImU32 surface;
  ImU32 surfaceSunken;
  ImU32 surfaceHover;
  ImU32 surfaceActive;
  ImU32 cardBorder;
  // radii and shadows
  float radiusSm = 8.0f;   // small chips, menu items, icon buttons
  float radiusMd = 10.0f;  // controls: buttons, inputs, selects, segmented
  float radiusLg = 16.0f;  // glass cards, sidebar, popovers
  Shadow shadowSm;         // 0 1px 2px / 6%
  Shadow shadowMd;         // 0 10px 30px / 10%

  // ---- reskin additions (DESIGN.md) ----
  bool dark = false;        // dark interface (true) or light interface (false), from themeIsLight()
  float radiusXs = 6.0f;    // badges, tiny swatches
  float radiusXl = 20.0f;   // modals
  float controlH = 34.0f;   // button / input / select height
  float controlHSm = 26.0f; // compact controls
  ImU32 warning;
  ImU32 dangerSoft;         // danger ~14%: destructive hover, error badges
  ImU32 successSoft;
  ImU32 warningSoft;
  ImU32 accentText;         // the accent tuned to read as text/icon on glass
  ImU32 accentSoft;         // accent ~14%: active nav pill, selected row, chip
  ImU32 accentSoftHover;    // accent ~20%
  ImU32 focusRing;          // accent 30%: 3px focus ring
  ImU32 hairline;           // separators inside glass
  ImU32 fillSubtle;         // resting fill: chips, badges, tracks
  ImU32 fillHover;          // neutral hover pill
  ImU32 fillPressed;        // neutral pressed pill
  ImU32 controlBg;          // secondary button / raised segment (on glass)
  ImU32 controlBgHover;
  ImU32 inputBg;            // sunken glass: inputs, selects, tracks
  ImU32 inputBorder;
  ImU32 inputBorderHover;
  ImU32 glassTint;          // card glass tint (over the blurred backdrop)
  ImU32 glassTintRaised;    // popovers, menus, toasts, modals, tooltips
  ImU32 glassTintChrome;    // sidebar, floating pills
  ImU32 glassHighlight;     // 1px inner top highlight
  ImU32 glassBorder;        // hairline outer border
  ImU32 scrim;              // modal backdrop
  Shadow glassShadowNear;   // 0 1px 2px
  Shadow glassShadowFar;    // 0 10px 30px
  Shadow shadowLg;          // modals: 0 24px 60px
  TypeScale type;
  // ---- polish additions (append only) ----
  ImU32 accentSoftText;     // text/icons on accentSoft / accentSoftHover: >= 4.5:1 (selected chip, active nav icon)
  // ---- flat skin additions (append only) ----
  ImU32 fillActive;         // ink 6%: active nav row, selected neutral row
  ImU32 borderHover;        // ink 12-14%: card / panel border on hover
  // ---- light / dark additions (append only) ----
  ImU32 raisedBorder;       // ink 9%: hairline of raised panels (menus, toasts, modals)
  ImU32 ink;                // the opaque neutral the translucent fills are made of: white (dark UI) or black (light UI)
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
// The accent fill of primary controls: the accent gradient with a faint top sheen
// and a 1px inner highlight (progress fills, active toggles, primary buttons).
void fillAccentSheen(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float alpha = 1.0f, ImDrawFlags flags = 0);

// WCAG relative luminance (0..1) of a colour, alpha ignored.
float luminance(ImU32 c);

}  // namespace shiba::ui
