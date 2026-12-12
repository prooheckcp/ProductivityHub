// Tokens and the ImGui style for the reskin (native/DESIGN.md). The theme
// table and the background drawing live in backgrounds.cpp.
//
// Linear / Raycast style: flat near-solid panels with 1px hairlines, dense type
// in cool greys, one calm accent derived from the theme (its hue, toned). The
// theme's background shows at full strength (backgrounds.cpp); the interface is
// light on light themes and dark on the rest (themeIsLight, Gradient::tone).
#include "shiba/ui/theme.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace shiba::ui {
namespace {

Tokens g_tokens;

float channelLinear(int c) {
  const float s = static_cast<float>(c) / 255.0f;
  return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
}

// Chroma (max - min channel, 0..1): how colourful, independent of lightness.
float chroma(ImU32 c) {
  const int r = (c >> IM_COL32_R_SHIFT) & 0xFF, g = (c >> IM_COL32_G_SHIFT) & 0xFF, b = (c >> IM_COL32_B_SHIFT) & 0xFF;
  return static_cast<float>(std::max({r, g, b}) - std::min({r, g, b})) / 255.0f;
}

float contrastRatio(ImU32 a, ImU32 b) {
  const float la = luminance(a), lb = luminance(b);
  return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

// Mixes `c` toward `toward` until it reaches `ratio` against `bg` (or gives up).
ImU32 ensureContrast(ImU32 c, ImU32 bg, ImU32 toward, float ratio) {
  ImU32 out = c;
  for (int i = 1; i <= 20 && contrastRatio(out, bg) < ratio; ++i) out = mix(toward, c, static_cast<float>(i) * 0.05f);
  return out;
}

// OKLCH (lightness 0..1, chroma, hue radians) for toning the accent.
float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float fromLinear(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

void toOklch(ImU32 c, float& L, float& C, float& H) {
  const float r = toLinear(((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f), g = toLinear(((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f),
              b = toLinear(((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f);
  const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
  const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
  const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
  L = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
  const float A = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
  const float B = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
  C = std::sqrt(A * A + B * B);
  H = std::atan2(B, A);
}

ImU32 fromOklch(float L, float C, float H) {
  // Reduce chroma until the colour fits in sRGB.
  for (int i = 0; i < 24; ++i, C *= 0.92f) {
    const float A = C * std::cos(H), B = C * std::sin(H);
    const float l = L + 0.3963377774f * A + 0.2158037573f * B;
    const float m = L - 0.1055613458f * A - 0.0638541728f * B;
    const float s = L - 0.0894841775f * A - 1.2914855480f * B;
    const float l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    const float r = 4.0767416621f * l3 - 3.3077115913f * m3 + 0.2309699292f * s3;
    const float g = -1.2684380046f * l3 + 2.6097574011f * m3 - 0.3413193965f * s3;
    const float b = -0.0041960863f * l3 - 0.7034186147f * m3 + 1.7076147010f * s3;
    const float e = 0.002f;
    if (r < -e || g < -e || b < -e || r > 1 + e || g > 1 + e || b > 1 + e) continue;
    return IM_COL32(static_cast<int>(std::lround(fromLinear(r) * 255.0f)), static_cast<int>(std::lround(fromLinear(g) * 255.0f)),
                    static_cast<int>(std::lround(fromLinear(b) * 255.0f)), 255);
  }
  const int v = static_cast<int>(std::lround(fromLinear(L * L * L) * 255.0f));
  return IM_COL32(v, v, v, 255);
}

TextStyle style(float size, int weight, ImU32 color, float lineHeight, float letterSpacing = 0.0f, bool tabular = false,
                bool uppercase = false) {
  TextStyle s;
  s.size = size;
  s.weight = weight;
  s.color = color;
  s.lineHeight = lineHeight;
  s.letterSpacing = letterSpacing;
  s.tabular = tabular;
  s.uppercase = uppercase;
  return s;
}

void applyImGuiStyle(const Tokens& t) {
  ImGuiStyle& s = ImGui::GetStyle();
  s.WindowPadding = ImVec2(0, 0);
  s.WindowRounding = 0;
  s.WindowBorderSize = 0;
  s.ChildRounding = 0;
  s.ChildBorderSize = 0;
  s.PopupRounding = 8;
  s.PopupBorderSize = 1;
  s.FramePadding = ImVec2(10, 6);
  s.FrameRounding = t.radiusMd;
  s.FrameBorderSize = 1;
  s.ItemSpacing = ImVec2(0, 0);  // CSS-like: no implicit margins; use ui::gap() and SameLine(0, px)
  s.ItemInnerSpacing = ImVec2(6, 6);
  s.IndentSpacing = 16;
  s.ScrollbarSize = 8;
  s.ScrollbarRounding = 999;
  s.ScrollbarPadding = 2;
  s.GrabMinSize = 24;
  s.GrabRounding = 999;
  s.TabRounding = t.radiusSm;
  s.SelectableTextAlign = ImVec2(0, 0.5f);
  s.DisabledAlpha = 0.45f;
  s.AntiAliasedLines = true;
  s.AntiAliasedFill = true;

  auto c = [](ImU32 col) { return ImGui::ColorConvertU32ToFloat4(col); };
  const ImU32 ink = t.ink;
  ImVec4* k = s.Colors;
  k[ImGuiCol_Text] = c(t.textPrimary);
  k[ImGuiCol_TextDisabled] = c(t.textTertiary);
  k[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_PopupBg] = c(t.surface);
  k[ImGuiCol_Border] = c(t.border);
  k[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_FrameBg] = c(t.inputBg);
  k[ImGuiCol_FrameBgHovered] = c(t.inputBg);
  k[ImGuiCol_FrameBgActive] = c(t.inputBg);
  k[ImGuiCol_TitleBg] = c(t.surface);
  k[ImGuiCol_TitleBgActive] = c(t.surface);
  k[ImGuiCol_TitleBgCollapsed] = c(t.surface);
  k[ImGuiCol_MenuBarBg] = c(t.surface);
  k[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ScrollbarGrab] = c(setAlpha(ink, 0.18f));
  k[ImGuiCol_ScrollbarGrabHovered] = c(setAlpha(ink, 0.28f));
  k[ImGuiCol_ScrollbarGrabActive] = c(setAlpha(ink, 0.36f));
  k[ImGuiCol_CheckMark] = c(t.accent);
  k[ImGuiCol_SliderGrab] = c(t.accent);
  k[ImGuiCol_SliderGrabActive] = c(t.accent2);
  k[ImGuiCol_Button] = c(t.controlBg);
  k[ImGuiCol_ButtonHovered] = c(t.controlBgHover);
  k[ImGuiCol_ButtonActive] = c(t.fillPressed);
  k[ImGuiCol_Header] = c(t.accentSoft);
  k[ImGuiCol_HeaderHovered] = c(t.fillHover);
  k[ImGuiCol_HeaderActive] = c(t.accentSoftHover);
  k[ImGuiCol_Separator] = c(t.hairline);
  k[ImGuiCol_SeparatorHovered] = c(t.accent);
  k[ImGuiCol_SeparatorActive] = c(t.accent);
  k[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ResizeGripHovered] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_ResizeGripActive] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_Tab] = c(t.fillSubtle);
  k[ImGuiCol_TabHovered] = c(t.fillHover);
  k[ImGuiCol_TabSelected] = c(t.controlBg);
  k[ImGuiCol_PlotLines] = c(t.accent);
  k[ImGuiCol_PlotHistogram] = c(t.accent);
  k[ImGuiCol_TableHeaderBg] = c(t.fillSubtle);
  k[ImGuiCol_TableBorderStrong] = c(t.border);
  k[ImGuiCol_TableBorderLight] = c(t.hairline);
  k[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
  k[ImGuiCol_TableRowBgAlt] = c(t.fillSubtle);
  k[ImGuiCol_TextSelectedBg] = c(setAlpha(t.accent, 0.28f));
  k[ImGuiCol_DragDropTarget] = c(t.accent);
  k[ImGuiCol_NavCursor] = c(t.focusRing);
  k[ImGuiCol_NavWindowingHighlight] = c(t.accent);
  k[ImGuiCol_NavWindowingDimBg] = c(t.scrim);
  k[ImGuiCol_ModalWindowDimBg] = c(t.scrim);
}

}  // namespace

float luminance(ImU32 c) {
  return 0.2126f * channelLinear((c >> IM_COL32_R_SHIFT) & 0xFF) + 0.7152f * channelLinear((c >> IM_COL32_G_SHIFT) & 0xFF) +
         0.0722f * channelLinear((c >> IM_COL32_B_SHIFT) & 0xFF);
}

bool themeIsLight(const Gradient& g) {
  if (g.tone != ThemeTone::Auto) return g.tone == ThemeTone::Light;
  return (luminance(g.stops[0]) + luminance(g.stops[1])) * 0.5f > 0.5f;
}

void applyTheme(const Gradient& g, const std::optional<std::string>& textColor) {
  Tokens t;
  t.gradient = &g;
  // The theme's background shows at full strength behind the interface; the
  // interface goes light on light themes and dark on the rest (themeIsLight).
  const bool dark = !themeIsLight(g);
  t.dark = dark;
  const ImU32 white = IM_COL32_WHITE;
  const ImU32 black = IM_COL32_BLACK;
  const ImU32 ink = dark ? white : black;  // neutral the translucent fills are made of
  t.ink = ink;
  const ImU32 shadowInk = rgba(0, 0, 0);
  // Flat surfaces (Linear / Raycast). Cards and the sidebar are near-solid (a
  // trace of the theme shows at ~6-8%), raised panels fully solid.
  //   dark:  card #141519, raised #1a1b1f, sidebar #0a0b0d, white hairlines
  //   light: card white,   raised white,   sidebar #f7f8fa, black hairlines
  const ImU32 cardSolid = dark ? hex("#141519") : hex("#ffffff");
  const ImU32 card = setAlpha(cardSolid, 0.94f);
  const ImU32 raised = dark ? hex("#1a1b1f") : hex("#ffffff");
  // Over the blurred background (sidebar.cpp), so it can let more through.
  const ImU32 chrome = dark ? setAlpha(hex("#0c0d11"), 0.66f) : setAlpha(hex("#f6f7fa"), 0.68f);
  const ImU32 onAccentDark = hex("#0b0c0f");  // label colour on light accents

  // ---- UI accent ----
  // The theme's lead colour (its first stop, or the closest colour of the theme
  // that is not a near-neutral or vanishing on the panel), toned in OKLCH so it
  // stays calm: dark UI lightness 0.58-0.70 / chroma <= 0.14 (Linear's #5e6ad2
  // territory); light UI lightness 0.45-0.55 / chroma <= 0.15 so it reads on white.
  ImU32 accent = g.stops[0];
  const float la = luminance(accent), lc = luminance(g.contrast);
  bool neutral = false;
  if (dark) {
    if (la > 0.8f) {
      if (chroma(g.contrast) > 0.35f) accent = g.contrast;  // near-white stop with a coloured ink (Sakura)
      else neutral = true;                                  // White
    } else if (contrastRatio(accent, cardSolid) < 1.8f) {
      if (lc > 0.3f && chroma(g.contrast) > 0.35f) accent = g.contrast;  // neon ink (Hacker, Space Invaders, Pac-Man)
      else if (chroma(g.stops[1]) > 0.2f) accent = g.stops[1];         // coloured second stop (Midnight, Snow...)
      else neutral = true;                                               // Dark
    }
  } else if (chroma(accent) < 0.15f) {
    if (chroma(g.contrast) > 0.35f) accent = g.contrast;            // Sakura: pale pink stop, deep pink ink
    else if (chroma(g.stops[1]) > 0.2f) accent = g.stops[1];        // a coloured second stop
    else neutral = true;                                             // White
  }
  if (neutral) {
    accent = dark ? hex("#e2e4e9") : hex("#1f2023");  // a neutral accent, Vercel-style
  } else {
    float L, C, H;
    toOklch(accent, L, C, H);
    accent = dark ? fromOklch(std::clamp(L, 0.58f, 0.70f), std::min(C, 0.14f), H)
                  : fromOklch(std::clamp(L, 0.45f, 0.55f), std::min(C, 0.15f), H);
  }
  const ImU32 accent2 = mix(accent, black, 0.86f);
  // Label colour on the accent fill: white where it reads (>= 3:1), otherwise a
  // dark ink (the theme's own dark ink if it has one).
  ImU32 onAccent = white;
  if (contrastRatio(white, accent) < 3.0f) onAccent = lc < 0.08f ? g.contrast : onAccentDark;
  t.accent = accent;
  t.accent2 = accent2;
  t.accentContrast = onAccent;
  // Fallback fill behind everything while the background image is not ready
  // (the theme's background normally covers it).
  t.bg = dark ? hex("#0d0e11") : hex("#f4f5f7");

  // ---- text ----
  const bool customText = textColor.has_value() && !textColor->empty();
  t.textPrimary = customText ? hex(*textColor) : (dark ? hex("#eeeff1") : hex("#1b1c1f"));
  t.textSecondary = dark ? hex("#8a8f98") : hex("#6b6f76");
  t.textTertiary = dark ? hex("#5c6068") : hex("#9a9ea6");
  // Text straight on the theme's background (page titles, the home clock):
  // white on the dark-UI themes (with a soft shadow, the backgrounds are often
  // bright colour), near-black on the light ones.
  t.onBgText = customText ? t.textPrimary : (dark ? hex("#ffffff") : hex("#1b1c1f"));
  t.onBgTextShadow = dark ? Shadow{1.0f, 3.0f, rgba(0, 0, 0, 0.35f)} : Shadow{0.0f, 0.0f, 0};

  // ---- status ----
  t.danger = dark ? hex("#eb5757") : hex("#d93636");
  t.success = dark ? hex("#4cb782") : hex("#1f8a5b");
  t.warning = dark ? hex("#f2994a") : hex("#c66a10");
  t.dangerSoft = setAlpha(t.danger, dark ? 0.14f : 0.10f);
  t.successSoft = setAlpha(t.success, dark ? 0.14f : 0.10f);
  t.warningSoft = setAlpha(t.warning, dark ? 0.14f : 0.12f);

  // ---- panels (the glass API draws flat surfaces) ----
  t.glassTint = card;
  t.glassTintRaised = raised;
  t.glassTintChrome = chrome;
  t.glassHighlight = setAlpha(white, 0.0f);  // no inner highlight (white kept for code that reads it as a colour)
  t.glassBorder = setAlpha(ink, dark ? 0.07f : 0.08f);
  t.raisedBorder = setAlpha(ink, 0.09f);
  if (dark) {
    t.glassShadowNear = Shadow{1.0f, 2.0f, setAlpha(shadowInk, 0.24f)};
    t.glassShadowFar = Shadow{6.0f, 20.0f, setAlpha(shadowInk, 0.32f)};
    t.shadowLg = Shadow{12.0f, 40.0f, setAlpha(shadowInk, 0.48f)};
    t.scrim = rgba(4, 5, 7, 0.62f);
  } else {
    t.glassShadowNear = Shadow{1.0f, 2.0f, setAlpha(shadowInk, 0.06f)};
    t.glassShadowFar = Shadow{6.0f, 20.0f, setAlpha(shadowInk, 0.10f)};
    t.shadowLg = Shadow{12.0f, 40.0f, setAlpha(shadowInk, 0.18f)};
    t.scrim = rgba(12, 14, 18, 0.36f);
  }
  t.shadowSm = t.glassShadowNear;
  t.shadowMd = t.glassShadowFar;

  // ---- fills (translucent ink: they work on any surface) ----
  t.hairline = setAlpha(ink, 0.06f);
  t.border = setAlpha(ink, 0.08f);
  t.fillSubtle = setAlpha(ink, dark ? 0.04f : 0.035f);
  t.fillHover = setAlpha(ink, dark ? 0.05f : 0.04f);
  t.fillPressed = setAlpha(ink, dark ? 0.08f : 0.07f);
  t.fillActive = setAlpha(ink, dark ? 0.06f : 0.055f);
  t.borderHover = setAlpha(ink, dark ? 0.12f : 0.14f);
  // Secondary buttons: a solid surface + hairline border.
  t.controlBg = dark ? hex("#18191d") : hex("#ffffff");
  t.controlBgHover = dark ? hex("#1f2025") : hex("#f4f5f7");
  // Inputs: an inset (translucent black, so it is darker than any surface).
  t.inputBg = dark ? rgba(0, 0, 0, 0.24f) : rgba(0, 0, 0, 0.035f);
  t.inputBorder = setAlpha(ink, dark ? 0.08f : 0.09f);
  t.inputBorderHover = setAlpha(ink, dark ? 0.14f : 0.16f);

  // ---- accent derivatives ----
  t.accentText = ensureContrast(accent, cardSolid, dark ? white : black, 4.5f);
  t.accentSoft = setAlpha(accent, dark ? 0.16f : 0.12f);
  t.accentSoftHover = setAlpha(accent, dark ? 0.24f : 0.18f);
  t.focusRing = setAlpha(accent, dark ? 0.40f : 0.35f);
  {
    // Text on the accent-soft pill: push accentText toward the ink until it
    // reads at 4.5:1 on the hover (strongest) pill, and never weaker than
    // textSecondary, so a selected label never looks weaker than its neighbours.
    auto over = [](ImU32 fg, ImU32 bg) {
      const float a = static_cast<float>((fg >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
      return mix(fg | IM_COL32_A_MASK, bg, a);
    };
    const ImU32 pill = over(t.accentSoftHover, cardSolid);
    const ImU32 toward = dark ? white : black;
    ImU32 st = ensureContrast(t.accentText, pill, toward, 4.6f);
    auto weaker = [&](ImU32 c) { return dark ? luminance(c) < luminance(t.textSecondary) : luminance(c) > luminance(t.textSecondary); };
    for (int i = 1; i <= 20 && weaker(st); ++i) st = mix(toward, st, 0.05f);
    t.accentSoftText = st;
  }

  // ---- opaque surfaces (legacy and ImGui popups) ----
  t.surface = cardSolid;
  t.surfaceSunken = dark ? hex("#0f1013") : hex("#f4f5f7");
  t.surfaceHover = dark ? hex("#1a1b1f") : hex("#f4f5f7");
  t.surfaceActive = dark ? hex("#202126") : hex("#eceef1");
  t.cardBorder = t.glassBorder;

  // ---- radii and control sizes (denser) ----
  t.radiusXs = 4.0f;
  t.radiusSm = 6.0f;
  t.radiusMd = 6.0f;
  t.radiusLg = 10.0f;
  t.radiusXl = 12.0f;
  t.controlH = 30.0f;
  t.controlHSm = 24.0f;

  // ---- type scale (denser) ----
  TypeScale& ty = t.type;
  ty.display = style(30.0f, 650, t.textPrimary, 1.15f, -0.6f, true);
  ty.title = style(21.0f, 600, t.textPrimary, 1.25f, -0.3f);
  ty.heading = style(14.0f, 600, t.textPrimary, 1.4f, -0.1f);
  ty.subheading = style(13.0f, 550, t.textPrimary, 1.4f);
  ty.body = style(13.0f, 400, t.textPrimary, 1.5f);
  ty.bodyStrong = style(13.0f, 550, t.textPrimary, 1.5f);
  ty.secondary = style(12.5f, 400, t.textSecondary, 1.45f);
  ty.caption = style(11.5f, 400, t.textTertiary, 1.4f);
  ty.label = style(10.5f, 600, t.textTertiary, 1.4f, 0.5f, false, true);
  ty.stat = style(20.0f, 600, t.textPrimary, 1.2f, -0.3f, true);
  ty.statSmall = style(14.0f, 600, t.textPrimary, 1.3f, 0.0f, true);
  ty.button = style(13.0f, 500, t.textPrimary, 1.4f);

  g_tokens = t;
  if (ImGui::GetCurrentContext() != nullptr) applyImGuiStyle(g_tokens);
}

const Tokens& tokens() {
  if (g_tokens.gradient == nullptr) applyTheme(getGradient(kDefaultGradientId), std::nullopt);
  return g_tokens;
}

void fillAccentGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImDrawFlags flags) {
  const Tokens& t = tokens();
  fillRoundedGradient(dl, min, max, rounding, 135.0f, t.accent, t.accent2, flags);
}

void fillAccentSheen(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float alpha, ImDrawFlags flags) {
  // Flat (Linear / Raycast): the accent as a solid fill, no sheen or highlight.
  dl->AddRectFilled(min, max, withAlpha(tokens().accent, alpha), rounding, flags);
}

}  // namespace shiba::ui
