// Tokens and the ImGui style for the reskin (native/DESIGN.md). The theme
// table and the background drawing live in backgrounds.cpp.
//
// Dark mode on every theme: graphite translucent glass (~62% over the blurred
// wallpaper), hairline white borders, light cool-grey text. Accents keep each
// theme's colours, except where a stop would vanish on dark glass (near-black
// stops, near-white stops), which use the closest theme colour that reads.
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
  s.PopupRounding = 12;
  s.PopupBorderSize = 1;
  s.FramePadding = ImVec2(10, 7);
  s.FrameRounding = t.radiusMd;
  s.FrameBorderSize = 1;
  s.ItemSpacing = ImVec2(0, 0);  // CSS-like: no implicit margins; use ui::gap() and SameLine(0, px)
  s.ItemInnerSpacing = ImVec2(6, 6);
  s.IndentSpacing = 16;
  s.ScrollbarSize = 10;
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
  const ImU32 ink = t.dark ? IM_COL32_WHITE : rgba(10, 14, 24);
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

void applyTheme(const Gradient& g, const std::optional<std::string>& textColor) {
  Tokens t;
  t.gradient = &g;
  // Dark chrome on every theme (the dark-mode reskin): graphite glass, light text.
  // `dark` stays a field so code that still branches on it takes the dark side.
  constexpr bool dark = true;
  t.dark = dark;
  const ImU32 white = IM_COL32_WHITE;
  const ImU32 ink = white;                    // neutral used for translucent fills
  const ImU32 shadowInk = rgba(0, 0, 0);
  const ImU32 darkGlass = hex("#1a1b20");     // what glass mostly reads as (contrast reference)
  const ImU32 onAccentDark = hex("#0b0c0f");  // label colour on light accents

  // ---- UI accent ----
  // The theme's first stop where it reads on dark glass; otherwise the closest
  // colour of the theme that does (lifted ink colour, neon contrast colour, the
  // coloured second stop, or a light neutral for the neutral themes).
  ImU32 accent = g.stops[0], accent2 = g.stops[1];
  const float la = luminance(accent), lc = luminance(g.contrast);
  if (la > 0.8f) {
    if (chroma(g.contrast) > 0.35f) {
      // Near-white stop with a coloured ink (Sakura): the ink, lifted to read on dark.
      accent = ensureContrast(g.contrast, darkGlass, white, 3.6f);
      accent2 = mix(accent, IM_COL32_BLACK, 0.84f);
    } else {
      // Near-white neutral (White): a light neutral accent, Vercel-style.
      accent = hex("#ededef");
      accent2 = hex("#c9ccd3");
    }
  } else if (contrastRatio(accent, darkGlass) < 1.8f) {
    if (lc > 0.3f && chroma(g.contrast) > 0.35f) {
      // A neon ink colour (Hacker, Space Invaders, Pac-Man): lead with it.
      accent = g.contrast;
      accent2 = mix(g.contrast, IM_COL32_BLACK, 0.8f);
    } else if (chroma(accent2) > 0.2f) {
      // A coloured second stop (Midnight, Antigravity, Blizzard, Snow): lifted until it reads.
      accent = ensureContrast(accent2, darkGlass, white, 3.0f);
      accent2 = ensureContrast(mix(accent2, accent, 0.6f), darkGlass, white, 2.2f);
    } else {
      // Neutral stops (Dark): a light neutral accent.
      accent = hex("#e8eaef");
      accent2 = hex("#c9ced8");
    }
  } else {
    // Coloured stops: keep them, lifted a touch where they sink into the glass.
    accent = ensureContrast(accent, darkGlass, white, 2.8f);
    accent2 = ensureContrast(accent2, darkGlass, white, 2.2f);
  }
  // Label colour on the accent fill: white where it reads (>= 3:1 against the
  // fill's lighter end), otherwise a dark ink (the theme's own dark ink if it has one).
  ImU32 onAccent = white;
  if (contrastRatio(white, accent) < 3.0f) onAccent = lc < 0.08f ? g.contrast : onAccentDark;
  t.accent = accent;
  t.accent2 = accent2;
  t.accentContrast = onAccent;
  t.bg = mix(hex("#0b0c10"), g.stops[1], 0.9f);

  // ---- text (cool neutral greys) ----
  const bool customText = textColor.has_value() && !textColor->empty();
  t.textPrimary = customText ? hex(*textColor) : hex("#ecedee");
  t.textSecondary = hex("#a1a1aa");
  t.textTertiary = hex("#71717a");
  // Text straight on the (now always dark) wallpaper: the theme's contrast colour
  // where it is light (white, neon green, Pac-Man yellow...), else near-white.
  t.onBgText = customText ? hex(*textColor) : (lc > 0.45f ? g.contrast : hex("#f2f3f5"));
  t.onBgTextShadow = Shadow{1.0f, 3.0f, rgba(0, 0, 0, 0.45f)};

  // ---- status (tuned for dark) ----
  t.danger = hex("#ff6369");
  t.success = hex("#3dd68c");
  t.warning = hex("#f5b544");
  t.dangerSoft = setAlpha(t.danger, 0.16f);
  t.successSoft = setAlpha(t.success, 0.16f);
  t.warningSoft = setAlpha(t.warning, 0.16f);

  // ---- glass: graphite, a breath of the accent ----
  const bool effect = g.kind == ThemeKind::Effect;
  const ImU32 glassBase = mix(hex("#14151a"), accent, 0.965f);
  const ImU32 raisedBase = mix(hex("#191a20"), accent, 0.965f);
  const ImU32 chromeBase = mix(hex("#0e0f13"), accent, 0.97f);
  // Busy animated wallpapers get a slightly denser body so text keeps reading.
  t.glassTint = setAlpha(glassBase, effect ? 0.70f : 0.62f);
  t.glassTintRaised = setAlpha(raisedBase, effect ? 0.84f : 0.80f);
  t.glassTintChrome = setAlpha(chromeBase, effect ? 0.66f : 0.58f);
  t.glassHighlight = setAlpha(white, 0.07f);
  t.glassBorder = setAlpha(white, 0.09f);
  t.glassShadowNear = Shadow{1.0f, 2.0f, setAlpha(shadowInk, 0.32f)};
  t.glassShadowFar = Shadow{12.0f, 32.0f, setAlpha(shadowInk, 0.40f)};
  t.shadowLg = Shadow{24.0f, 64.0f, setAlpha(shadowInk, 0.60f)};
  t.shadowSm = t.glassShadowNear;
  t.shadowMd = t.glassShadowFar;
  t.scrim = rgba(4, 5, 8, 0.60f);

  // ---- fills (translucent white: they work on any glass) ----
  t.hairline = setAlpha(ink, 0.07f);
  t.border = setAlpha(ink, 0.10f);
  t.fillSubtle = setAlpha(ink, 0.05f);
  t.fillHover = setAlpha(ink, 0.07f);
  t.fillPressed = setAlpha(ink, 0.11f);
  // Secondary buttons: dark glass, a step lighter than the card under them.
  t.controlBg = setAlpha(mix(hex("#24252c"), accent, 0.97f), effect ? 0.84f : 0.72f);
  t.controlBgHover = setAlpha(mix(hex("#2d2e36"), accent, 0.97f), effect ? 0.90f : 0.82f);
  t.inputBg = setAlpha(white, 0.045f);
  t.inputBorder = setAlpha(ink, 0.10f);
  t.inputBorderHover = setAlpha(ink, 0.17f);

  // ---- accent derivatives ----
  t.accentText = ensureContrast(accent, darkGlass, white, 4.5f);
  t.accentSoft = setAlpha(t.accentText, 0.18f);
  t.accentSoftHover = setAlpha(t.accentText, 0.26f);
  t.focusRing = setAlpha(t.accentText, 0.35f);
  {
    // Text on the accent-soft pill: push accentText toward white until it reads
    // at 4.5:1 on the hover (strongest) pill, and never dimmer than
    // textSecondary, so a selected label never looks weaker than its neighbours.
    auto over = [](ImU32 fg, ImU32 bg) {
      const float a = static_cast<float>((fg >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
      return mix(fg | IM_COL32_A_MASK, bg, a);
    };
    const ImU32 pill = over(t.accentSoftHover, darkGlass);
    ImU32 st = ensureContrast(t.accentText, pill, white, 4.6f);
    for (int i = 1; i <= 20 && luminance(st) < luminance(t.textSecondary); ++i) st = mix(white, st, 0.05f);
    t.accentSoftText = st;
  }

  // ---- opaque surfaces (legacy and ImGui popups) ----
  t.surface = mix(hex("#1b1c21"), accent, 0.965f);
  t.surfaceSunken = mix(t.surface, IM_COL32_BLACK, 0.8f);
  t.surfaceHover = mix(t.surface, white, 0.95f);
  t.surfaceActive = mix(t.surface, white, 0.9f);
  t.cardBorder = t.glassBorder;

  // ---- type scale ----
  TypeScale& ty = t.type;
  ty.display = style(34.0f, 700, t.textPrimary, 1.15f, -0.8f, true);
  ty.title = style(28.0f, 700, t.textPrimary, 1.2f, -0.5f);
  ty.heading = style(15.5f, 600, t.textPrimary, 1.35f, -0.15f);
  ty.subheading = style(13.5f, 600, t.textPrimary, 1.4f);
  ty.body = style(13.5f, 400, t.textPrimary, 1.5f);
  ty.bodyStrong = style(13.5f, 550, t.textPrimary, 1.5f);
  ty.secondary = style(13.0f, 400, t.textSecondary, 1.45f);
  ty.caption = style(12.0f, 400, t.textTertiary, 1.4f);
  ty.label = style(11.0f, 600, t.textTertiary, 1.4f, 0.66f, false, true);
  ty.stat = style(22.0f, 650, t.textPrimary, 1.2f, -0.3f, true);
  ty.statSmall = style(15.0f, 600, t.textPrimary, 1.3f, 0.0f, true);
  ty.button = style(13.0f, 550, t.textPrimary, 1.4f);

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
  const Tokens& t = tokens();
  fillRoundedGradient(dl, min, max, rounding, 135.0f, withAlpha(t.accent, alpha), withAlpha(mix(t.accent, t.accent2, 0.45f), alpha),
                      flags);
  const float h = max.y - min.y;
  if (h < 3.0f) return;
  // Top sheen: white 16% fading out by mid-height.
  ImDrawFlags top = ImDrawFlags_RoundTop;
  if (flags & ImDrawFlags_RoundMask_) {
    top = flags & (ImDrawFlags_RoundTopLeft | ImDrawFlags_RoundTopRight);
    if (top == 0) top = ImDrawFlags_RoundNone;
  }
  const float sheenH = h * 0.55f;
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRectFilled(min, ImVec2(max.x, min.y + sheenH), IM_COL32_WHITE, std::min(rounding, sheenH), top);
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float k = std::clamp(1.0f - (v.pos.y - min.y) / sheenH, 0.0f, 1.0f);
    const float a = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;  // keeps AA fringes
    v.col = setAlpha(IM_COL32_WHITE, 0.16f * alpha * k * a);
  }
  // 1px inner top highlight.
  if (h >= 12.0f && rounding <= h * 0.5f + 0.5f) {
    const int v1 = dl->VtxBuffer.Size;
    dl->AddRect(ImVec2(min.x + 0.5f, min.y + 0.5f), ImVec2(max.x - 0.5f, max.y - 0.5f), IM_COL32_WHITE, std::max(0.0f, rounding - 0.5f),
                1.0f, flags);
    for (int i = v1; i < dl->VtxBuffer.Size; ++i) {
      ImDrawVert& v = dl->VtxBuffer[i];
      const float k = std::clamp(1.0f - (v.pos.y - min.y) / std::min(h, 10.0f), 0.0f, 1.0f);
      const float a = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
      v.col = setAlpha(IM_COL32_WHITE, 0.32f * alpha * k * a);
    }
  }
}

}  // namespace shiba::ui
