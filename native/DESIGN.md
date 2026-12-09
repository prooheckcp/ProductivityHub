# Shiba Track native: design system (reskin)

The look every screen uses: a dark-mode app on every theme, calm and crisp,
depth from translucency, hairlines and soft deep shadows (Linear, Raycast,
Arc, Vercel in dark mode). **Layout and behaviour do not change**: same
screens, regions, controls and order. Only the look changes.

Everything here is in code. Read the headers, they are short:

| What | Where |
|---|---|
| Tokens, type scale, spacing | `ui/include/shiba/ui/theme.hpp` (`tokens()`, `space::`) |
| Text API (tracking, tabular figures, uppercase) | `ui/include/shiba/ui/text.hpp` |
| Glass panels, backdrop | `ui/include/shiba/ui/glass.hpp` |
| Card (glass) | `ui/include/shiba/ui/widgets/card.hpp` |
| Recipes (section header, label, chip, badge, stat tile, list row, divider) | `ui/include/shiba/ui/widgets/recipes.hpp` |
| Everything at once | `#include "shiba/ui/widgets.hpp"` |
| Live gallery | route `/dev/widgets` (and `/dev/modal`) |

Rule of thumb for phase 2: **no literal colours, radii, shadows or font sizes in
screen code.** Use `tokens()`, `tokens().type.*`, `space::*`, `glassPanel` /
`beginCard`, and the recipes. If something is missing, compose it from tokens
the same way the recipes do (read `ui/src/widgets/recipes.cpp`).

---

## 1. Chrome: dark mode on every theme

The app is a dark-mode app (think Linear, Raycast, Arc, Vercel in dark mode) on
**every** theme. There is one chrome: graphite translucent glass over a dark
wallpaper, hairline white borders, light cool-grey text. Themes keep their
identity through the **accent** and the **wallpaper hues** (deep glows on a
near-black base), not through a light or dark UI.

`tokens().dark` is always `true`. It stays in the struct so older code that
branches on it takes the dark side; **new code must not branch on it** (or on
theme ids). If something must look different per theme, derive it from
`accent` / `gradient->stops`.

Text **on the wallpaper** (page titles, the home clock, anything not on glass)
uses `t.onBgText` with `shadow = true`. With dark wallpapers everywhere it is
the theme's contrast colour when that is light (white; hacker green; Pac-Man
yellow; Space Invaders mint; snow ice) and `#f2f3f5` otherwise. Text **on
glass** uses `textPrimary / textSecondary / textTertiary`.

Theme ids, the theme picker and saved settings are unchanged (no migration):
only how each theme resolves changed.

## 2. Colour tokens

`const Tokens& t = tokens();` All values below are what `applyTheme()` computes.
"accent" = the UI accent (below). Contrast reference for accents: `#1a1b20`
(what glass mostly reads as).

### Text (cool neutral greys)

| Token | Value | Use |
|---|---|---|
| `textPrimary` | `#ecedee` | titles, body, values (the user's text colour setting overrides it) |
| `textSecondary` | `#a1a1aa` | descriptions, meta, inactive labels |
| `textTertiary` | `#71717a` | captions, placeholders, small-caps labels, chevrons |
| `onBgText` | theme contrast if light, else `#f2f3f5` | text straight on the wallpaper (+ `shadow = true`, black 45%) |
| `accentText` | accent lifted to 4.5:1 on glass | links, active icons, selected text, accent numbers |
| `accentSoftText` | accentText lifted to 4.6:1 on `accentSoftHover`, never dimmer than `textSecondary` | text/icons on accent-soft pills |

### Accent

| Token | Value | Use |
|---|---|---|
| `accent`, `accent2` | the theme's stops (see rules) | fills: primary buttons, progress, toggles, charts (`fillAccentSheen`, `fillAccentGradient`) |
| `accentContrast` | white where it reaches 3:1 on `accent`, else a dark ink (the theme's own dark contrast colour, or `#0b0c0f`) | label/icon colour on primary buttons, accent pills |
| `accentSoft` | accentText 18% | active nav pill, selected row, selected chip, icon squares |
| `accentSoftHover` | accentText 26% | hover over an accent-soft element |
| `focusRing` | accentText 35% | 3px focus ring outside inputs/selects |

Accent rules (`applyTheme`):
- near-white first stop: a coloured ink is lifted to 3.6:1 (Sakura → pink);
  a neutral one becomes a light neutral `#ededef` (White → Vercel-style
  white buttons with dark labels);
- first stop vanishes on dark glass (< 1.8:1): a neon contrast colour leads
  (Hacker, Space Invaders, Pac-Man); else the coloured second stop lifted to 3:1
  (Midnight, Antigravity, Blizzard, Snow); else light neutral `#e8eaef` (Dark);
- otherwise the stops, lifted to 2.8:1 / 2.2:1 where needed.

Resolved values:

| Theme | accent | label on accent | accentText |
|---|---|---|---|
| indigo | `#6366f1` | `#ffffff` | `#7375f2` |
| ocean | `#06b6d4` | `#0b0c0f` | `#06b6d4` |
| sunset | `#f97316` | `#0b0c0f` | `#f97316` |
| pink | `#ec4899` | `#ffffff` | `#ec4899` |
| grape | `#a855f7` | `#ffffff` | `#ac5ef7` |
| gold | `#f59e0b` | `#0b0c0f` | `#f59e0b` |
| yellow | `#fde047` | `#422006` | `#fde047` |
| green | `#22c55e` | `#0b0c0f` | `#22c55e` |
| midnight | `#584fe6` | `#ffffff` | `#827bec` |
| dark | `#e8eaef` | `#0b0c0f` | `#e8eaef` |
| white | `#ededef` | `#1f2937` | `#ededef` |
| rainbow | `#ff5f6d` | `#0b0c0f` | `#ff5f6d` |
| forest | `#22c55e` | `#0b0c0f` | `#22c55e` |
| doge | `#fde68a` | `#4a2e00` | `#fde68a` |
| sakura | `#d03f7a` | `#ffffff` | `#d75c8e` |
| underwater | `#3ec6e0` | `#0b0c0f` | `#3ec6e0` |
| snow | `#4b6895` | `#ffffff` | `#6f86aa` |
| summer | `#7dd3fc` | `#7a2e0e` | `#7dd3fc` |
| hacker | `#39ff88` | `#0b0c0f` | `#39ff88` |
| antigravity | `#7956b0` | `#ffffff` | `#9478c0` |
| aquarium | `#4fc3d9` | `#0b0c0f` | `#4fc3d9` |
| blizzard | `#526b92` | `#ffffff` | `#7589a8` |
| spaceinvaders | `#8affc1` | `#0b0c0f` | `#8affc1` |
| flappybird | `#4ec0ca` | `#0d3b2e` | `#4ec0ca` |
| pacman | `#ffe11a` | `#0b0c0f` | `#ffe11a` |
| platformer | `#7ec0ff` | `#112233` | `#7ec0ff` |
| tokyo | `#ffa62b` | `#0b0c0f` | `#ffa62b` |

The raw stops stay in `t.gradient->stops` (only backgrounds should need them).

### Status (tuned for dark)

| Token | Value | Soft variant (`*Soft`) |
|---|---|---|
| `danger` | `#ff6369` | 16% |
| `success` | `#3dd68c` | 16% |
| `warning` | `#f5b544` | 16% |

The danger **button** fills with `danger` deepened 20% (`mix(danger, black, 0.8)`)
so its white label reads at >= 4:1.

### Neutral fills (translucent white: they work on any glass)

| Token | Value | Use |
|---|---|---|
| `hairline` | white 7% | separators inside glass, list dividers |
| `border` | white 10% | control outlines, table borders |
| `fillSubtle` | white 5% | resting chips, badges, tracks, empty-state well, zebra rows |
| `fillHover` | white 7% | hover pill (rows, ghost buttons, icon buttons) |
| `fillPressed` | white 11% | pressed overlay |
| `controlBg` / `controlBgHover` | `#24252c` 72% / `#2d2e36` 82% (effect themes 84% / 90%), +3% accent | secondary buttons (dark glass, a step lighter than the card) |
| `inputBg` | white 4.5% | inputs, selects, segmented/tabs track ("sunken") |
| `inputBorder` / `inputBorderHover` | white 10% / 17% | input outline |

### Glass (graphite, +3.5% accent)

| Token | Colour themes | Effect themes | Use |
|---|---|---|---|
| `glassTint` | `#14151a` 62% | 70% | cards, panels (`GlassLevel::Card`) |
| `glassTintRaised` | `#191a20` 80% | 84% | popovers, menus, toasts, modals, tooltips (`Raised`) |
| `glassTintChrome` | `#0e0f13` 58% | 66% | sidebar, floating pills on the wallpaper (`Chrome`) |
| `glassHighlight` | white 7% | | 1px inner top highlight |
| `glassBorder` | white 9% | | hairline outer border |
| `scrim` | `rgba(4,5,8,.60)` | | modal backdrop (ImGui `ModalWindowDimBg`) |

With no blur source (onboarding over a fresh window, the overlay window, tests)
`glassPanel` raises the tint to 86%.

### Legacy opaque surfaces

`surface` (`#1b1c21` + 3.5% accent), `surfaceSunken`, `surfaceHover`,
`surfaceActive`, `cardBorder` still exist so unconverted code keeps working,
and ImGui popups use `surface`. **Do not use them in new code**: on glass use
`fillSubtle / fillHover / fillPressed / accentSoft`, for panels use
`glassPanel` or `beginCard`.

### Wallpapers (ui/src/backgrounds.cpp)

- **Colour themes**: a near-black base tinted with the theme's hue
  (`#0a0a15 → #100b22` for indigo), the theme's colours as 4 deep glows
  (blended in OKLab), vignette 0.40-0.44, ~3% grain. Light themes became their
  dark counterparts: White = graphite with a very faint cool glow, Yellow =
  near-black with amber/gold glows, Rainbow = six small colour glows on
  near-black.
- **Animated themes**: scenes are unchanged. The bright ones (sakura, summer,
  forest, doge, platformer, flappybird, underwater, aquarium) get a dark grade:
  the static sky under the scene is dimmed in OKLab lightness (x0.42-0.80) and a
  night wash (a deep tinted colour, ~0.25-0.56 alpha, top to bottom) goes over
  sky and scene (`drawThemeGrade`, called by `drawAppBackground`). Scenes that
  are already dark (snow, hacker, antigravity, blizzard, space invaders,
  pac-man, tokyo) are as they were.
- **Swatches** (Settings, onboarding) render the real wallpaper with
  `drawThemeSwatch(dl, min, max, gradient)` (cached per theme; glows boosted 1.5x
  so small boxes still tell themes apart); animated previews get
  `drawThemeGrade(..., 1.4f)` over their painted still.

## 3. Radii, shadows, sizes, spacing

| Token | Value | Use |
|---|---|---|
| `radiusXs` | 6 | badges, swatches |
| `radiusSm` | 8 | menu items, icon buttons, icon squares |
| `radiusMd` | 10 | controls: buttons, inputs, selects, segmented, list rows |
| `radiusLg` | 16 | glass cards, sidebar, popovers (12 for small popovers) |
| `radiusXl` | 20 | modals |
| pill | `height / 2` | chips, toggles, progress |
| `glassShadowNear` (= `shadowSm`) | 0 1px 2px, black 32% | every glass panel and raised control |
| `glassShadowFar` (= `shadowMd`) | 0 12px 32px, black 40% | glass panels |
| `shadowLg` | 0 24px 64px, black 60% | modals |
| `controlH` | 34 | buttons, inputs, selects |
| `controlHSm` | 26 | chips, compact controls, segmented items |

Draw panel shadows with `drawGlassShadow(dl, min, max, r, opacity, elevation)`;
`glassPanel` does it for you.

Spacing scale (`namespace space`): `x0_5`=2, `x1`=4, `x1_5`=6, `x2`=8, `x3`=12,
`x4`=16, `x5`=20, `x6`=24, `x8`=32, `x10`=40. Use them for `gap()`,
`SameLine(0, ...)` and padding.

| Where | Value |
|---|---|
| content padding | 32 top, 40 sides (the layout sets it) |
| page header → content | 24 (pageHeader adds it) |
| between cards / sections | `space::x4` (16) |
| card padding | 22 × 20 (`CardOptions` default); stat tiles 18 × 16 |
| card title → content | `space::x3` (12) (sectionHeader adds it) |
| label → control | 6 (formLabel adds it) |
| between form fields | 14 |
| button row gap | `space::x2` (8) |
| chip row gap | 6 |
| list rows | 36 high (48 with a subtitle), no gap, hover pill radius 10 |

## 4. Typography

System font (SF Pro on macOS). The scale is `tokens().type`, each a full
`TextStyle` with its colour resolved:

| Style | Size / weight | Tracking | Line height | Colour | Use |
|---|---|---|---|---|---|
| `display` | 34 / 700 | -0.8px | 1.15 | primary | hero timers, big numbers (tabular) |
| `title` | 28 / 700 | -0.5px | 1.2 | primary | page title (pageHeader draws it in `onBgText`) |
| `heading` | 15.5 / 600 | -0.15px | 1.35 | primary | card / section titles, modal titles |
| `subheading` | 13.5 / 600 | 0 | 1.4 | primary | list-row titles, emphasised labels |
| `body` | 13.5 / 400 | 0 | 1.5 | primary | running text |
| `bodyStrong` | 13.5 / 550 | 0 | 1.5 | primary | inline emphasis |
| `secondary` | 13 / 400 | 0 | 1.45 | secondary | descriptions, meta |
| `caption` | 12 / 400 | 0 | 1.4 | tertiary | timestamps, hints, subtitles |
| `label` | 11 / 600, UPPERCASE | +0.66px | 1.4 | tertiary | small-caps section labels |
| `stat` | 22 / 650 | -0.3px | 1.2 | primary | stat tiles (tabular) |
| `statSmall` | 15 / 600 | 0 | 1.3 | primary | durations in rows, inline numbers (tabular) |
| `button` | 13 / 550 | 0 | 1.4 | primary | control labels |

`TextStyle` gained three fields (appended, so positional initialisers still
compile): `letterSpacing` (px), `tabular` (equal-width digits: SF's `tnum`
is not reachable through FreeType, so digits are laid in cells of the widest
digit and centred), `uppercase`. They work in `text()`, `drawText()`,
`textSize(s, style)` and `ellipsize(s, maxWidth, style)`; `tabularDigitWidth(size,
weight)` gives the cell. Wrapping ignores letter-spacing (keep tracked text short).

```cpp
const Tokens& t = tokens();
text("Focus time", t.type.heading);
TextStyle d = t.type.secondary;  // copy, then adjust
d.wrap = true;
text(description, d);
drawText(dl, pos, formatDuration(ms), t.type.statSmall);  // tabular: digits don't jitter
```

Timers and counters that tick: always a `tabular` style (`display`, `stat`,
`statSmall`, or set `s.tabular = true`).

## 5. Glass

How it works: the app renders the window background (gradient + animated
scene) into an off-screen texture only when it changes (theme, resize, or a new
scene frame), then blurs a 1/8-scale copy (linear downsample chain + three
5-tap Kawase passes). `glassPanel` samples that blurred copy at its own screen
rectangle and adds the tint, a faint top-lighter gradient, the 1px inner top
highlight, the hairline border and the two layered shadows. Static themes pay
nothing per frame; with no blur source (onboarding, overlay window, tests,
`SHIBA_GLASS=0`) panels fall back to a dense tint.

```cpp
// Any panel you draw yourself:
GlassStyle gs;                 // Card level, radiusLg, shadows, highlight, border
gs.level = GlassLevel::Raised; // popover / floating card
gs.rounding = 12.0f;
gs.opacity = fadeT;            // entrance/exit fades
gs.elevation = hoverT;         // 0..1 deeper far shadow
glassPanel(dl, min, max, gs);
```

Panels sample the **backdrop**, not what is under them: a glass panel inside a
card shows the wallpaper, so do not nest glass. Inside a card use fills
(`fillSubtle`, `accentSoft`, `inputBg`) instead.

Full-window backgrounds must go through `drawBackdrop(dl, min, max)` (the app
layout does this) rather than `drawAppBackground`, or glass has nothing fresh to
sample.

## 6. Controls (already restyled; just call them)

| Widget | Look |
|---|---|
| `button` | 34px, radius 10, 13/550. Primary: accent gradient + top sheen + inner highlight, label `accentContrast`, hover brightens (white 10%), press darkens (black 12%). Secondary: dark glass `controlBg` + inner highlight + `inputBorder`. Ghost: text with a `fillHover` pill. Danger: `danger` deepened 20% with the same sheen, white label. Disabled 45%. No lift. |
| `iconButton` | transparent, `fillHover` pill on hover, `fillPressed` on press; `bordered` = chrome-glass chip (floating pills). |
| `beginCard/endCard` | glass card, radius 16, hover lift 2px with deeper shadow (`lift = false` or `beginGlassCard` for static sections). New options: `level`, `glass`, `hoverHighlight` (faint fill on hover for clickable cards). `background` paints over the glass. |
| `beginModal` / `confirmDialog` | raised glass, radius 20, `shadowLg`, scrim, 15.5/600 title, round close button, hairline separators, fades and rises 8px. |
| `textInput` | 34px sunken glass (`inputBg`, `inputBorder`), hover border, focus: accent border + 3px `focusRing`. Default font now 13/400. |
| `select`, `iconSelect` | 34px sunken glass trigger, chevron, focus ring while open; menu = raised glass popover (fades in 140ms), selected row `accentSoft` + check. |
| `toggle` | 40×24, sunken track, accent-sheen fill when on, white knob that stretches on press. |
| `segmented` | sunken track, raised pill (white 16%) sliding to the selection. |
| `tabs` | same, equal-width, sliding pill. |
| `tooltip` | raised glass, radius 8, 12px text. |
| `progressBar` | 6px `fillSubtle`-like track, accent-sheen fill, 11.5/600 tabular label. |
| `emptyState` | `fillSubtle` well with a soft dashed `border` outline, heading + secondary text. |
| `pageHeader` | `type.title` in `onBgText` with shadow, subtitle 13.5 at 78%. |
| sidebar, user chip, toasts | floating chrome glass (inset 10), accent-soft active pill; toasts are raised glass with a status dot. |

All transitions are 90-180ms eased tweens (`tween()`), which request frames only
while they move. Use `detail::interaction(id, hovered, held)` (in
`widgets/util.hpp`) for hover/press values in custom widgets.

## 7. Recipes (copy-paste)

All snippets assume `using namespace shiba::ui;` and `const Tokens& t = tokens();`.

### Glass card with a section header

```cpp
beginCard("today");                                   // glass, padding 22x20
sectionHeader(tr("home.today"), "3 sessions", [] {    // heading + muted meta + actions
  button(tr("common.viewAll") + "##today", ButtonOptions{ButtonVariant::Ghost});
});
// ...content...
endCard();
gap(space::x4);
```

A static section without hover lift: `beginGlassCard("id")` / `endGlassCard()`.
A clickable card: `CardOptions o; o.hoverHighlight = true; beginCard("id", o); ... if (endCard()) open();`

### Small-caps label

```cpp
sectionLabel("Upcoming");      // 11/600 uppercase +0.66px tertiary, 8px below
```

### List row

```cpp
ListRowOptions row;
row.icon = IconId::Timer;           // 30px accent-soft square (or row.iconColor = t.success)
row.title = timer.name;             // type.subheading
row.subtitle = "Started 9:30";      // type.caption
row.trailing = formatClock(ms);     // tabular secondary, right-aligned
row.selected = id == selectedId;    // accent-soft background
row.chevron = true;                 // navigates
if (listRow(("##t" + timer.id).c_str(), row)) select(timer.id);
```

Rows sit flush (no gap). Between groups use `divider()`.

Custom rows: hover pill = `fillHover` (radius 10), selected = `accentSoft`,
title `type.subheading`, meta `type.caption`, numbers `type.statSmall` or
`secondary` with `tabular = true`.

### Stat tile

```cpp
const float w = (ImGui::GetContentRegionAvail().x - 2 * space::x4) / 3.0f;
statTile("##tracked", formatDuration(ms), "Tracked today", IconId::Timer, w);
ImGui::SameLine(0, space::x4);
statTile("##tasks", std::to_string(n), "Tasks completed", IconId::Check, w);
```

Inside an existing card, the bare version: `text(value, t.type.stat); gap(2); text(label, t.type.secondary);`

### Chip and badge

```cpp
if (chip("##f-all", "All", filter == 0)) filter = 0;          // 26px pill, accent-soft when selected
ImGui::SameLine(0, 6);
if (chip("##f-work", "Work", filter == 1, IconId::Tag)) filter = 1;

badge("Done", Tone::Success);        // 20px, tinted fill + tone text; Neutral/Accent/Success/Warning/Danger
ImGui::SameLine(0, 6);
badge("Overdue", Tone::Danger);
```

Custom pill: fill `fillSubtle` (or `accentSoft` / `*Soft`), radius `h / 2`,
hairline outline, text 12.5/500 `textSecondary` (selected: 600 `accentText`).

### Input row

```cpp
formLabel("Name");
const float bw = buttonSize("Add").x;
textInput("##name", &name, TextInputOptions{.placeholder = "e.g. Deep work", .width = ImGui::GetContentRegionAvail().x - bw - space::x2});
ImGui::SameLine(0, space::x2);
if (button("Add", ButtonOptions{.variant = ButtonVariant::Primary})) add();
gap(14);
```

Inputs, selects and buttons are all 34px, so they line up on one row.

### Toolbar

```cpp
// A row of controls in its own glass strip (e.g. above a list or editor).
CardOptions bar;
bar.padding = ImVec2(space::x2, space::x2);
bar.rounding = 12.0f;
beginGlassCard("##toolbar", bar);
static int view = 0;
segmented("##view", &view, {"List", "Board"});
ImGui::SameLine(0, space::x2);
iconButton("##filter", IconId::Filter, IconButtonOptions{.size = 32, .tooltip = "Filter"});
endGlassCard();
```

On the wallpaper (page header actions) controls need no strip: buttons already
carry their own surface.

### Empty state

```cpp
emptyState("No timers yet", "Create a timer to start tracking where your time goes.", [] {
  button("Create timer", ButtonOptions{ButtonVariant::Primary, IconId::Plus});
});
```

### Popover / menu

```cpp
detail::PanelStyle ps;          // widgets/util.hpp: raised glass, radius 12, fades in
ps.width = 200.0f;
if (detail::beginPanelPopup("##menu", anchorBottomLeft, ps)) {
  // rows: 30px high, radius 8, hover fillHover * 1.4, selected accentSoft + Check icon in accentText
  detail::endPanelPopup();
}
```

### Floating card (corner widgets, toasts)

```cpp
GlassStyle gs;
gs.level = GlassLevel::Raised;
gs.rounding = 14.0f;
gs.elevation = 1.0f;
glassPanel(dl, min, max, gs);
```

## 8. Hard-coded values to replace (phase 2 checklist)

Run these in your screen folder and replace every hit unless it is data (a
user-chosen colour, an image tint, a chart series colour taken from data):

```sh
grep -nE 'IM_COL32\(|rgba\(|hex\("#' <files>                  # literal colours
grep -nE 'IM_COL32_WHITE|IM_COL32_BLACK' <files>             # white/black text or fills
grep -nE 'TextStyle\{[0-9]' <files>                          # literal type sizes
grep -nE 'pushFont\(|FontScope' <files>                      # literal font sizes
grep -nE 'AddRect(Filled)?\([^;]*, [0-9.]+f?\)' <files>       # literal radii
grep -nE 'drawShadow\(|Shadow\{' <files>                     # hand-made shadows
grep -nE '\.surface(Sunken|Hover|Active)?\b|cardBorder' <files>  # legacy opaque surfaces
grep -nE 'radius(Sm|Md|Lg) *[-+]' <files>                    # radius arithmetic
grep -nE 'gap\([0-9]|SameLine\(0, [0-9]' <files>             # spacing outside the scale
```

| Found | Replace with |
|---|---|
| a card drawn by hand (`AddRectFilled(..., t.surface, ...)` + border + shadow) | `beginCard` / `beginGlassCard`, or `glassPanel(dl, min, max)` |
| `t.surface` as a fill inside a card | nothing (the glass shows), or `fillSubtle` |
| `t.surfaceHover` / `surfaceActive` hover/selected fills | `fillHover` / `fillPressed` / `accentSoft` |
| `t.surfaceSunken` wells, tracks | `inputBg` (interactive) or `fillSubtle` (static) |
| `t.border` lines inside glass | `hairline` |
| white text/icons (`IM_COL32_WHITE`, `rgba(255,255,255,a)`) on old dark sidebar-like areas | `textPrimary` / `textSecondary` / `textTertiary` |
| `rgba(0,0,0,a)` scrims | `scrim` |
| `hex("#d13438")`, reds/greens/oranges | `danger` / `success` / `warning` (+ `*Soft` for fills) |
| accent used as text or icon colour | `accentText` |
| accent at low alpha (`setAlpha(t.accent, .1x)`) | `accentSoft` / `accentSoftHover` |
| `TextStyle{22.0f, 650, ...}` style values | the nearest `t.type.*` (table in section 4) |
| `TextStyle{12.x, ...}` meta text | `t.type.caption` or `t.type.secondary` |
| timer/clock/stat numbers | a tabular style (`display`, `stat`, `statSmall`, or `tabular = true`) |
| radii 6..20 literals | `radiusXs/Sm/Md/Lg/Xl`, pills `h / 2` |
| `Shadow{...}` literals | `drawGlassShadow` or `glassShadowNear/Far`, `shadowLg` |
| bespoke hover colour switches | `tween()` 120-180ms (or `detail::interaction`) so hover eases |
| gaps 10/14/18/22 etc. | the spacing scale (14 is fine between form fields) |

Keep: layout sizes (widths, column counts, positions), image tints, user data
colours (timer/project colours, note colours), the theme previews in
Settings (they draw the themes themselves), chart series colours.

Check every screen in at least: indigo, white (graphite, lowest colour),
green (light accent: dark labels on primary buttons), midnight, and the effect
themes sakura (graded), forest (graded) and tokyo (ungraded). Text on glass
must stay readable on all of them; accent labels must read on their fill.
