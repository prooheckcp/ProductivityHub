# Shiba Track native: design system (Linear / Raycast skin)

The look every screen uses: **flat near-black surfaces, a sidebar attached to the
window edge, 1px hairline borders instead of glass, small dense text, one calm
accent.** Themes show as a quiet glow on the canvas (animated themes keep
animating under a dark scrim); hiding the interface (the eye toggle on Home)
shows the full wallpaper. **Layout and behaviour do not change**: same screens,
regions, controls and order. Only the look changes.

Everything here is in code. Read the headers, they are short:

| What | Where |
|---|---|
| Tokens, type scale, spacing | `ui/include/shiba/ui/theme.hpp` (`tokens()`, `space::`), values in `ui/src/theme.cpp` |
| Text API (tracking, tabular figures, uppercase) | `ui/include/shiba/ui/text.hpp` |
| Panels (`glassPanel`: now a flat surface + hairline), backdrop cache | `ui/include/shiba/ui/glass.hpp` |
| Canvas / wallpapers | `ui/src/backgrounds.cpp`, `ui/include/shiba/ui/backgrounds.hpp` |
| Card | `ui/include/shiba/ui/widgets/card.hpp` |
| Recipes (section header, label, chip, badge, stat tile, list row, divider) | `ui/include/shiba/ui/widgets/recipes.hpp` |
| Sidebar | `ui/src/widgets/sidebar.cpp`, `ui/include/shiba/ui/widgets/sidebar.hpp` |
| Everything at once | `#include "shiba/ui/widgets.hpp"` |
| Live gallery | route `/dev/widgets` (and `/dev/modal`) |

Rule of thumb: **no literal colours, radii, shadows or font sizes in screen
code.** Use `tokens()`, `tokens().type.*`, `space::*`, `glassPanel` /
`beginCard`, and the recipes. If something is missing, compose it from tokens
the same way the recipes do (read `ui/src/widgets/recipes.cpp`).

(The API keeps its "glass" names (`glassPanel`, `GlassLevel`, `glassTint*`) so
no call site had to change; they now draw solid surfaces.)

---

## 1. Canvas, sidebar and themes

**Canvas.** `t.bg` = `#0d0e11`, the same on every theme.

- **Colour themes** (interface shown): the flat canvas plus a soft glow in the
  theme's first two hues near the top (OKLab blend ~17% / ~12% at the glow
  centres, which sit just above the window's top edge at 46% and 90% of the
  width) and a faint third one at the bottom right (~6%), with light grain as
  dither (`renderQuiet` in `backgrounds.cpp`; static, cached at window size).
- **Animated themes** (interface shown): the scene keeps animating (with its
  night grade for the bright scenes) under a canvas-coloured scrim at 70%
  (`kSceneScrim`), so it reads as ambience.
- **Wallpaper mode** (`app().wallpaperOnly`, the eye toggle): the full
  wallpaper as before (deep glows, vignette, grain; scenes at full strength).
  `appBackgroundFullStrength()` reports the mode; the backdrop cache keys on it.
- **Swatches** (Settings, onboarding) show the full wallpaper of each theme.

**Sidebar** (`sidebar.cpp`): attached at x = 0, full window height,
`kSidebarWidth` 220, `kSidebarInset` 0. Solid `glassTintChrome` (`#0a0b0d`,
a step darker than the canvas) with a 1px right hairline (`glassBorder`, white
7%). Brand row at y 48 (the macOS traffic lights sit at x 19-73, y 18-34 in
the 52pt unified toolbar band, inside the sidebar's top). Nav rows: 30px high,
13px text (450, active 550), 16px icons in muted grey, radius 6, 8px side
padding; sub-rows 28px, 12.5px text, 14px icons, indented 22px. Active row:
`fillActive` (white 6%) + `textPrimary` text and icon; hover: `fillSubtle`
(white 4%). An open section whose child is active gets primary text but no
fill (the child row carries it). Settings row and the user chip (26px avatar,
40px button) sit at the bottom under hairlines.

**Window drag.** The whole sidebar column is the drag region
(`app_layout.cpp`, `g_dragRect`), minus every interactive item: each control in
the sidebar calls `markNoDrag()` right after it is submitted (brand, collapse
button, the two nav child windows, the user chip). Any new interactive item in
the sidebar needs `markNoDrag()` too, or SDL swallows its mouse events on
macOS. Only the `##sidebar` root window drags.

**Content** starts at x 220 + 40 (padding 32 top, 40 sides). With the sidebar
hidden the content starts at x 40, y 60 (below the toolbar band, clear of the
traffic lights and the 32x28 show-sidebar button at x 88, y 12).

`tokens().dark` is always `true`. It stays in the struct so older code that
branches on it takes the dark side; **new code must not branch on it** (or on
theme ids). If something must look different per theme, derive it from
`accent` / `gradient->stops`.

Text on the canvas (page titles, the home clock) uses `t.onBgText`, which is
now `textPrimary`; `onBgTextShadow` is transparent (no text shadows).

## 2. Colour tokens

`const Tokens& t = tokens();` All values below are what `applyTheme()` computes.

### Surfaces

| Token | Value | Use |
|---|---|---|
| `bg` | `#0d0e11` | the canvas |
| `glassTint` (= `surface`) | `#141519` | cards, panels (`GlassLevel::Card`), ImGui popups |
| `glassTintRaised` | `#1a1b1f` | popovers, menus, toasts, modals, tooltips (`Raised`) |
| `glassTintChrome` | `#0a0b0d` | the sidebar (`Chrome`) |
| `controlBg` / `controlBgHover` | `#18191d` / `#1f2025` | secondary buttons, selected segment |
| `inputBg` | black 24% (a darker inset on any surface) | inputs, selects, segmented/tabs track |
| `surfaceSunken` / `surfaceHover` / `surfaceActive` | `#0f1013` / `#1a1b1f` / `#202126` | legacy opaque fills |
| `scrim` | `rgba(4,5,7,.62)` | modal backdrop (ImGui `ModalWindowDimBg`) |

### Lines and fills (translucent white: they work on any surface)

| Token | Value | Use |
|---|---|---|
| `glassBorder` (= `cardBorder`) | white 7% | the 1px hairline of every card / panel / the sidebar edge |
| `borderHover` | white 12% | a card's hairline on hover (cards with `lift`, or `GlassStyle::elevation`) |
| `hairline` | white 6% | separators, list dividers |
| `border` | white 8% | control outlines, table borders, chips |
| `inputBorder` / `inputBorderHover` | white 8% / 14% | input outline |
| `fillSubtle` | white 4% | resting chips, badges, tracks, nav hover |
| `fillHover` | white 5% | hover pill (rows, ghost buttons, icon buttons) |
| `fillActive` | white 6% | active nav row, selected neutral row (list rows, note list, menus) |
| `fillPressed` | white 8% | pressed overlay |
| `glassHighlight` | white 0% | the old inner top highlight, now off (the colour is still white for code that reads it with `setAlpha`) |

### Text

| Token | Value | Use |
|---|---|---|
| `textPrimary` | `#eeeff1` | titles, body, values (the user's text colour setting overrides it) |
| `textSecondary` | `#8a8f98` | descriptions, meta, inactive nav labels, icons |
| `textTertiary` | `#5c6068` | captions, placeholders, small-caps labels, chevrons |
| `onBgText` | = `textPrimary` | text straight on the canvas |
| `accentText` | accent lifted to 4.5:1 on `#141519` | links, accent icons, accent numbers |
| `accentSoftText` | accentText lifted to 4.6:1 on `accentSoftHover` | text/icons on accent-soft pills |

### Accent (one per theme)

| Token | Value | Use |
|---|---|---|
| `accent` | the theme's lead colour, toned (below) | primary buttons, progress, toggles, charts, focus |
| `accent2` | `accent` 14% darker | the far end of `fillAccentGradient` (charts) |
| `accentContrast` | white where it reaches 3:1 on `accent`, else a dark ink | label/icon colour on the accent |
| `accentSoft` / `accentSoftHover` | accent 16% / 24% | selected chips, accent icon squares, selected options |
| `focusRing` | accent 40% | 2px focus ring outside inputs/selects |

Accent rule (`applyTheme`): pick the theme's lead colour (the first stop; a
coloured ink for near-white stops like Sakura; a neon ink or the coloured
second stop where the first stop vanishes on a dark panel; a light neutral
`#e2e4e9` for White and Dark), then tone it in OKLCH: chroma capped at 0.14,
lightness held in 0.58-0.70. Every theme keeps its hue, none shouts (the
indigo default lands near Linear's `#5e6ad2`). Resolved values:

| Theme | accent | label on accent | accentText |
|---|---|---|---|
| indigo | `#6871cd` | `#ffffff` | `#7078d0` |
| ocean | `#27b0cb` | `#0b0c0f` | `#27b0cb` |
| sunset | `#e3804b` | `#0b0c0f` | `#e3804b` |
| pink | `#d16996` | `#ffffff` | `#d16996` |
| grape | `#9b70cc` | `#ffffff` | `#9b70cc` |
| gold | `#d58d25` | `#0b0c0f` | `#d58d25` |
| yellow | `#b69e16` | `#422006` | `#b69e16` |
| green | `#56b66d` | `#0b0c0f` | `#56b66d` |
| midnight | `#6770cb` | `#ffffff` | `#6f77ce` |
| dark | `#e2e4e9` | `#0b0c0f` | `#e2e4e9` |
| white | `#e2e4e9` | `#1f2937` | `#e2e4e9` |
| rainbow | `#e7767b` | `#0b0c0f` | `#e7767b` |
| forest | `#56b66d` | `#0b0c0f` | `#56b66d` |
| doge | `#b49e41` | `#4a2e00` | `#b49e41` |
| sakura | `#bb5171` | `#ffffff` | `#c2627f` |
| underwater | `#1ab1cb` | `#0b0c0f` | `#1ab1cb` |
| snow | `#5b7bac` | `#ffffff` | `#6382b0` |
| summer | `#53aad1` | `#7a2e0e` | `#53aad1` |
| hacker | `#51b770` | `#0b0c0f` | `#51b770` |
| antigravity | `#8067c4` | `#ffffff` | `#8d76ca` |
| aquarium | `#37b0c5` | `#0b0c0f` | `#37b0c5` |
| blizzard | `#5b7bac` | `#ffffff` | `#6382b0` |
| spaceinvaders | `#3db87e` | `#0b0c0f` | `#3db87e` |
| flappybird | `#3cb1bb` | `#0d3b2e` | `#3cb1bb` |
| pacman | `#b49f17` | `#0b0c0f` | `#b49f17` |
| platformer | `#63a4e1` | `#112233` | `#63a4e1` |
| tokyo | `#d68c28` | `#0b0c0f` | `#d68c28` |

Locked themes resolve to the default until their achievement is unlocked.

### Status

| Token | Value | Soft variant (`*Soft`) |
|---|---|---|
| `danger` | `#eb5757` | 14% |
| `success` | `#4cb782` | 14% |
| `warning` | `#f2994a` | 14% |

## 3. Radii, shadows, sizes, spacing

| Token | Value | Use |
|---|---|---|
| `radiusXs` | 4 | badges, swatches |
| `radiusSm` | 6 | menu items, icon buttons, icon squares, chips |
| `radiusMd` | 6 | controls: buttons, inputs, selects, segmented, list rows |
| `radiusLg` | 10 | cards, panels |
| `radiusXl` | 12 | modals, the onboarding card |
| popovers / menus / tooltips | 8 / 8 / 6 | `PanelStyle::rounding` default 8 |
| `glassShadowNear` (= `shadowSm`) | 0 1px 2px, black 24% | raised panels |
| `glassShadowFar` (= `shadowMd`) | 0 6px 20px, black 32% | raised panels (popovers, toasts) |
| `shadowLg` | 0 12px 40px, black 48% | modals |
| `controlH` | 30 | buttons, inputs, selects, segmented |
| `controlHSm` | 24 | chips, compact controls |

**Cards and panels have no shadow.** Only `GlassLevel::Raised` panels draw
one (small), so menus, toasts and modals separate from what is under them.

Spacing scale (`namespace space`): `x0_5`=2, `x1`=4, `x1_5`=6, `x2`=8, `x3`=12,
`x4`=16, `x5`=20, `x6`=24, `x8`=32, `x10`=40. Use them for `gap()`,
`SameLine(0, ...)` and padding.

| Where | Value |
|---|---|
| content padding | 32 top, 40 sides (the layout sets it; 60 top with the sidebar hidden) |
| page header → content | 20 (pageHeader adds it) |
| between cards / sections | `space::x4` (16) |
| card padding | 20 × 18 (`CardOptions` default); stat tiles 16 × 14 |
| card title → content | 10 (sectionHeader adds it) |
| label → control | 6 (formLabel adds it) |
| button row gap | `space::x2` (8) |
| list rows | 32 high (44 with a subtitle), no gap, hover pill radius 6 |

## 4. Typography

The user's font setting (system, mono, rounded...) applies to everything; the
scale only sets size, weight and tracking. The scale is `tokens().type`, each a
full `TextStyle` with its colour resolved:

| Style | Size / weight | Tracking | Line height | Colour | Use |
|---|---|---|---|---|---|
| `display` | 30 / 650 | -0.6px | 1.15 | primary | hero timers, big numbers (tabular) |
| `title` | 21 / 600 | -0.3px | 1.25 | primary | page title |
| `heading` | 14 / 600 | -0.1px | 1.4 | primary | card / section titles, modal titles |
| `subheading` | 13 / 550 | 0 | 1.4 | primary | list-row titles, emphasised labels |
| `body` | 13 / 400 | 0 | 1.5 | primary | running text |
| `bodyStrong` | 13 / 550 | 0 | 1.5 | primary | inline emphasis |
| `secondary` | 12.5 / 400 | 0 | 1.45 | secondary | descriptions, meta |
| `caption` | 11.5 / 400 | 0 | 1.4 | tertiary | timestamps, hints, subtitles |
| `label` | 10.5 / 600, UPPERCASE | +0.5px | 1.4 | tertiary | small-caps section labels |
| `stat` | 20 / 600 | -0.3px | 1.2 | primary | stat tiles (tabular) |
| `statSmall` | 14 / 600 | 0 | 1.3 | primary | durations in rows, inline numbers (tabular) |
| `button` | 13 / 500 | 0 | 1.4 | primary | control labels |

Page header: `title` + a 13/400 `textSecondary` subtitle, 2px apart.

`TextStyle` fields `letterSpacing` (px), `tabular` (equal-width digits laid in
cells of the widest digit) and `uppercase` work in `text()`, `drawText()`,
`textSize(s, style)` and `ellipsize(s, maxWidth, style)`.

**Crisp text:** every glyph goes through `runGlyphs` / `addTextCrisp`
(`ui/src/text.cpp`), which snaps glyph quads to device pixels. Do not draw text
any other way; QA's `13_crispness` checks it. Round the y of text you position
by hand (`std::round`) so the snapped line does not shimmer.

```cpp
const Tokens& t = tokens();
text("Focus time", t.type.heading);
TextStyle d = t.type.secondary;  // copy, then adjust
d.wrap = true;
text(description, d);
drawText(dl, pos, formatDuration(ms), t.type.statSmall);  // tabular: digits don't jitter
```

Timers and counters that tick: always a `tabular` style.

## 5. Panels (`glassPanel`) and the backdrop

`glassPanel(dl, min, max, style)` draws a **flat panel**: the level's solid
surface (`Card` `#141519`, `Raised` `#1a1b1f`, `Chrome` `#0a0b0d`, or
`style.tint`) and a 1px hairline (`glassBorder`; raised panels white 9%). No
blur, no inner highlight. `Raised` panels add a small shadow (scaled by
`elevation`); on `Card` panels `elevation` (0..1, e.g. a hover tween)
brightens the hairline toward `borderHover` instead.

```cpp
GlassStyle gs;                 // Card level, radiusLg, hairline
gs.level = GlassLevel::Raised; // popover / floating card
gs.rounding = 8.0f;
gs.opacity = fadeT;            // entrance/exit fades
gs.elevation = hoverT;         // Card: brighter hairline; Raised: deeper shadow
glassPanel(dl, min, max, gs);
```

**Backdrop.** The window background (canvas or wallpaper, plus the animated
scene) is still rendered into an off-screen texture only when it changes
(theme, resize, wallpaper mode, a new scene frame) and drawn as one quad, so a
static theme costs nothing per frame. The blur passes are **skipped**: the app
builds only the sharp copy (`app/src/main.cpp`, `GlassPipeline::ensure(...,
blur = false)`), so no downsample chain or Kawase passes run.
`SHIBA_GLASS_BLUR=1` brings the blurred copy back for experiments
(`drawBlurredBackdrop` returns false without it). Full-window backgrounds must
go through `drawBackdrop(dl, min, max)` (the app layout does this).

## 6. Controls (already restyled; just call them)

| Widget | Look |
|---|---|
| `button` | 30px, radius 6, 13/500, padding 0 12px. Primary: flat `accent`, label `accentContrast`, hover lightens (white 8%), press darkens. Secondary: `controlBg` + `inputBorder` hairline (hover `controlBgHover` / `inputBorderHover`). Ghost: text with a `fillHover` pill. Danger: red text on `dangerSoft` with a red hairline. Disabled 45%. |
| `iconButton` | transparent, `fillHover` pill on hover; `bordered` = a small card-surface chip with a hairline (floating pills). |
| `roundIconButton` | flat accent disc, or surface + hairline. |
| `beginCard/endCard` | flat card (`#141519`, hairline, radius 10, no shadow); with `lift` the hairline brightens on hover (no movement). `hoverHighlight` adds a faint fill on hover. `background` replaces the surface. |
| `beginModal` / `confirmDialog` | raised surface, radius 12, `shadowLg`, scrim, 14/600 title, square close button (radius 6), hairline separators, fades and rises 8px. |
| `textInput` | 30px inset (`inputBg`, `inputBorder`), hover border, focus: accent border + 2px `focusRing`. |
| `select`, `iconSelect` | 30px inset trigger, 12px chevron, focus ring while open; menu = raised popover (radius 8, 28px rows, selected `fillActive` + accent check). |
| `toggle` | 34×20, white 10% track (accent when on), 16px white knob. |
| `segmented` | inset track (2px padding), selected segment `controlBgHover` + hairline, 12.5/500. |
| `tabs` | same idea, equal-width. |
| `tooltip` | raised, radius 6, 12px text. |
| `progressBar` | 4px white-8% track, flat accent fill, 11.5/500 tabular label. |
| `chip` | 24px, radius 6, hairline; selected `accentSoft` + accent hairline. |
| `badge` | 18px, radius 4, tone fill + tone text, 11/500. |
| `emptyState` | faint well (white 2%) with a dashed `border` outline. |
| `pageHeader` | `type.title` + 13px secondary subtitle. |
| toasts | raised, radius 8, a 3px status dot. |
| user chip menu | raised popover above the chip, 30px rows. |

`fillAccentSheen` (kept for call sites) is now a flat accent fill.

All transitions are 90-180ms eased tweens (`tween()`), which request frames only
while they move. Use `detail::interaction(id, hovered, held)` (in
`widgets/util.hpp`) for hover/press values in custom widgets.

## 7. Recipes (copy-paste)

All snippets assume `using namespace shiba::ui;` and `const Tokens& t = tokens();`.

### Card with a section header

```cpp
beginCard("today");                                   // flat card, padding 20x18
sectionHeader(tr("home.today"), "3 sessions", [] {    // heading + muted meta + actions
  button(tr("common.viewAll") + "##today", ButtonOptions{ButtonVariant::Ghost});
});
// ...content...
endCard();
gap(space::x4);
```

A static section with no hover: `beginGlassCard("id")` / `endGlassCard()`.
A clickable card: `CardOptions o; o.hoverHighlight = true; beginCard("id", o); ... if (endCard()) open();`

### Small-caps label

```cpp
sectionLabel("Upcoming");      // 10.5/600 uppercase +0.5px tertiary, 8px below
```

### List row

```cpp
ListRowOptions row;
row.icon = IconId::Timer;           // 26px neutral square with a hairline (or row.iconColor = t.success)
row.title = timer.name;             // type.subheading
row.subtitle = "Started 9:30";      // type.caption
row.trailing = formatClock(ms);     // tabular secondary, right-aligned
row.selected = id == selectedId;    // fillActive background
row.chevron = true;                 // navigates
if (listRow(("##t" + timer.id).c_str(), row)) select(timer.id);
```

Rows sit flush (no gap). Between groups use `divider()`.

Custom rows: hover = `fillHover` (radius 6), selected = `fillActive`, title
`type.subheading`, meta `type.caption`, numbers `type.statSmall` or
`secondary` with `tabular = true`. Use the accent for selection only where the
selection is the point (a chosen option, a selected chip).

### Stat tile

```cpp
const float w = (ImGui::GetContentRegionAvail().x - 2 * space::x4) / 3.0f;
statTile("##tracked", formatDuration(ms), "Tracked today", IconId::Timer, w);
ImGui::SameLine(0, space::x4);
statTile("##tasks", std::to_string(n), "Tasks completed", IconId::Check, w);
```

### Chip and badge

```cpp
if (chip("##f-all", "All", filter == 0)) filter = 0;          // 24px, radius 6, accent-soft when selected
ImGui::SameLine(0, 6);
badge("Done", Tone::Success);        // 18px, tinted fill + tone text
```

### Input row

```cpp
formLabel("Name");
const float bw = buttonSize("Add").x;
textInput("##name", &name, TextInputOptions{.placeholder = "e.g. Deep work", .width = ImGui::GetContentRegionAvail().x - bw - space::x2});
ImGui::SameLine(0, space::x2);
if (button("Add", ButtonOptions{.variant = ButtonVariant::Primary})) add();
```

Inputs, selects and buttons are all 30px, so they line up on one row.

### Popover / menu

```cpp
detail::PanelStyle ps;          // widgets/util.hpp: raised, radius 8, fades in
ps.width = 200.0f;
if (detail::beginPanelPopup("##menu", anchorBottomLeft, ps)) {
  // rows: 28-30px high, radius 6, hover fillHover, selected fillActive + Check icon in accentText
  detail::endPanelPopup();
}
```

### Floating card (corner widgets, toasts, the overlay)

```cpp
GlassStyle gs;
gs.level = GlassLevel::Raised;
gs.rounding = 10.0f;
gs.elevation = 0.5f;
glassPanel(dl, min, max, gs);
```

The timer overlay (`ui/src/overlay/overlay.cpp`) uses exactly this: raised
cards (radius 10), rounded-square covers, a flat accent play button and a
secondary-style pin button (radius 6).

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
| `t.surface` as a fill inside a card | nothing (the card shows), or `fillSubtle` |
| `t.surfaceHover` / `surfaceActive` hover/selected fills | `fillHover` / `fillPressed` / `accentSoft` |
| `t.surfaceSunken` wells, tracks | `inputBg` (interactive) or `fillSubtle` (static) |
| `t.border` lines inside a card | `hairline` |
| white text/icons (`IM_COL32_WHITE`, `rgba(255,255,255,a)`) on old dark sidebar-like areas | `textPrimary` / `textSecondary` / `textTertiary` |
| `rgba(0,0,0,a)` scrims | `scrim` |
| `hex("#d13438")`, reds/greens/oranges | `danger` / `success` / `warning` (+ `*Soft` for fills) |
| accent used as text or icon colour | `accentText` |
| accent at low alpha (`setAlpha(t.accent, .1x)`) | `accentSoft` / `accentSoftHover` |
| `TextStyle{22.0f, 650, ...}` style values | the nearest `t.type.*` (table in section 4) |
| `TextStyle{12.x, ...}` meta text | `t.type.caption` or `t.type.secondary` |
| timer/clock/stat numbers | a tabular style (`display`, `stat`, `statSmall`, or `tabular = true`) |
| radii 6..20 literals | `radiusXs/Sm/Md/Lg/Xl`, pills `h / 2` |
| `Shadow{...}` literals | none on cards; raised panels get theirs from `glassPanel`; modals `shadowLg` |
| bespoke hover colour switches | `tween()` 120-180ms (or `detail::interaction`) so hover eases |
| gaps 10/14/18/22 etc. | the spacing scale (14 is fine between form fields) |

Keep: layout sizes (widths, column counts, positions), image tints, user data
colours (timer/project colours, note colours), the theme previews in
Settings (they draw the themes themselves), chart series colours.

Check every screen in at least: indigo, white (neutral accent, dark labels),
yellow and green (light accents: dark labels on primary buttons), midnight, and
the animated themes forest (graded) and tokyo (ungraded), with the interface
shown and in wallpaper mode. Accent labels must read on their fill.
