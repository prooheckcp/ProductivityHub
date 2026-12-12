# Shiba Track native: design system (Linear / Raycast skin)

The look every screen uses: **flat near-solid surfaces, a sidebar attached to
the window edge, 1px hairline borders instead of glass, small dense text, one
calm accent.** The theme's background shows **at full strength** behind the
interface (colour themes their own gradient, animated themes their scene), and
the interface goes **light on light themes and dark on the rest**, automatically
(no user switch). Hiding the interface (the eye toggle on Home) shows the same
background alone. **Layout and behaviour do not change**: same screens,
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
no call site had to change; they now draw flat, near-solid surfaces.)

---

## 1. Background, light / dark, sidebar

**Background** (`backgrounds.cpp`): one image per theme, at full strength,
rendered on the CPU at window size and cached; animated scenes draw over it.

- **Colour themes**: the theme's own gradient (its two stops at 135deg, or its
  CSS background for Rainbow), the body's 8% black wash, a light vignette and
  grain as dither.
- **Animated themes**: the scene's sky plus its soft colour fields, then the
  scene, ungraded and unscrimmed.
- **Wallpaper mode** (`app().wallpaperOnly`, the eye toggle): the same
  background with the interface hidden.
- **Swatches** (Settings, onboarding) show each theme's background.

**Light or dark interface** (`themeIsLight(g)` in `theme.cpp`, `Gradient::tone`
in `theme.hpp`, the `kTones` table in `backgrounds.cpp`). It is data, not a
per-screen heuristic:

- Colour themes are `ThemeTone::Auto`: light when the mean relative luminance
  of the two stops is above 0.5 (only White and Yellow today). Set `tone` on a
  colour theme to override the rule where it picks wrong (none need it now).
- Animated themes all have an explicit `tone`, chosen from how the scene looks
  behind the interface (day scenes light, night / deep scenes dark).

`tokens().dark` is real: `true` on the dark interface, `false` on the light
one. Prefer the tokens (`ink`, `fill*`, `border*`, `text*`, `onBgText`) over
branching; branch on `t.dark` only for a value with no token (and never on
theme ids). `t.ink` is the opaque neutral the translucent fills are made of
(white on dark, black on light): use `setAlpha(t.ink, a)` instead of a literal
white or black overlay. Fills over the accent or over photos (hover lightening
on a primary button, an image scrim) may stay literal white / black.

| Theme | Kind | Interface | How decided | Accent | Label on accent |
|---|---|---|---|---|---|
| indigo | colour | dark | luminance 0.19 | `#6871cd` | `#ffffff` |
| ocean | colour | dark | luminance 0.31 | `#27b0cb` | `#0b0c0f` |
| sunset | colour | dark | luminance 0.29 | `#e3804b` | `#0b0c0f` |
| pink | colour | dark | luminance 0.19 | `#d16996` | `#ffffff` |
| grape | colour | dark | luminance 0.20 | `#9b70cc` | `#ffffff` |
| gold | colour | dark | luminance 0.33 | `#d58d25` | `#0b0c0f` |
| yellow | colour | **light** | luminance 0.69 | `#827113` | `#ffffff` |
| green | colour | dark | luminance 0.29 | `#56b66d` | `#0b0c0f` |
| midnight | colour | dark | luminance 0.07 | `#6770cb` | `#ffffff` |
| dark | colour | dark | luminance 0.03 | `#e2e4e9` | `#0b0c0f` |
| white | colour | **light** | luminance 0.88 | `#1f2023` | `#ffffff` |
| rainbow | colour | dark | luminance 0.26 | `#e7767b` | `#0b0c0f` |
| forest | animated | **light** | explicit (scene) | `#0a883d` | `#ffffff` |
| doge | animated | **light** | explicit (scene) | `#847015` | `#ffffff` |
| sakura | animated | **light** | explicit (scene) | `#b44367` | `#ffffff` |
| underwater | animated | dark | explicit (scene) | `#1ab1cb` | `#0b0c0f` |
| snow | animated | dark | explicit (scene) | `#5b7bac` | `#ffffff` |
| summer | animated | **light** | explicit (scene) | `#1c7ca1` | `#ffffff` |
| hacker | animated | dark | explicit (scene) | `#51b770` | `#0b0c0f` |
| antigravity | animated | dark | explicit (scene) | `#8067c4` | `#ffffff` |
| aquarium | animated | dark | explicit (scene) | `#37b0c5` | `#0b0c0f` |
| blizzard | animated | dark | explicit (scene) | `#5b7bac` | `#ffffff` |
| spaceinvaders | animated | dark | explicit (scene) | `#3db87e` | `#0b0c0f` |
| flappybird | animated | **light** | explicit (scene) | `#00818a` | `#ffffff` |
| pacman | animated | dark | explicit (scene) | `#b49f17` | `#0b0c0f` |
| platformer | animated | **light** | explicit (scene) | `#3476b0` | `#ffffff` |
| tokyo | animated | dark | explicit (scene) | `#d68c28` | `#0b0c0f` |

Locked themes resolve to the default (indigo) until their achievement is
unlocked.

**Text on the background** (page titles and subtitles, the home clock,
achievements section labels, the calendar's month title): `t.onBgText` (white on
the dark interface with `onBgTextShadow` 0 1px 3px black 35%; `#1b1c1f` on the
light one, no shadow), secondary lines the same ink at 75% opacity. Animated
themes also get `pageHeader`'s soft legibility glow behind the header. Anything
else that sits straight on the background must bring its own surface: the
empty state and the segmented / tabs tracks paint `glassTint` under themselves
for that reason.

**Sidebar** (`sidebar.cpp`): a floating panel of frosted glass, 8px inside the
window (`kSidebarInset` 8, `kSidebarWidth` 212, radius 14). It draws the blurred
background (`drawBlurredBackdrop`), `glassTintChrome` over it (dark `#0c0d11` at
66%, light `#f6f7fa` at 68%), a hairline and a light top edge. Without a blurred
copy the tint goes to 94%. The collapse button is level with the macOS traffic
lights (x 19-73, y 18-34); the brand row is at y 48.

- Pages sit in labelled groups (`NavItem::section`): Home, Workspace, Time,
  Insights. Rows are 32px, 13px text (500, active 600), radius 8.
- Each page has a colour (`NavItem::rgb`) for its 22px icon tile: a 20% tint at
  rest, solid with a white icon when active. The active row is a raised pill.
- Child pages are text on a guide line under the parent's tile; the current one
  lights its piece of the line in the parent's colour and carries the pill.
- Quiet text here is the ink thinned to 62-78% (`quietInk`, `softInk`), not
  `textTertiary`: solid greys sink into a colourful background.
- Footer (44px): the account chip and the Settings button beside it.

**Window drag.** The whole sidebar column is the drag region
(`app_layout.cpp`, `g_dragRect`), minus every interactive item: each control in
the sidebar calls `markNoDrag()` right after it is submitted (brand, collapse
button, the nav child window, the user chip, Settings). Any new interactive item in
the sidebar needs `markNoDrag()` too, or SDL swallows its mouse events on
macOS. Only the `##sidebar` root window drags.

**Content** starts at x 220 + 40 (padding 32 top, 40 sides). With the sidebar
hidden the content starts at x 40, y 60 (below the toolbar band, clear of the
traffic lights and the 32x28 show-sidebar button at x 88, y 12).

## 2. Colour tokens

`const Tokens& t = tokens();` All values below are what `applyTheme()` computes,
for the dark interface and the light one.

### Surfaces

| Token | Dark | Light | Use |
|---|---|---|---|
| `bg` | `#0d0e11` | `#f4f5f7` | fallback fill while the background image is not ready |
| `glassTint` | `#141519` at 94% | white at 94% | cards, panels (`GlassLevel::Card`) |
| `surface` | `#141519` | `#ffffff` | the opaque card colour: ImGui popups, contrast reference |
| `glassTintRaised` | `#1a1b1f` | `#ffffff` | popovers, menus, toasts, modals, tooltips (`Raised`, opaque) |
| `glassTintChrome` | `#0c0d11` at 66% | `#f6f7fa` at 68% | the sidebar (`Chrome`) |
| `controlBg` / `controlBgHover` | `#18191d` / `#1f2025` | `#ffffff` / `#f4f5f7` | secondary buttons, selected segment |
| `inputBg` | black 24% | black 3.5% | inputs, selects, segmented/tabs track (an inset on any surface) |
| `surfaceSunken` / `surfaceHover` / `surfaceActive` | `#0f1013` / `#1a1b1f` / `#202126` | `#f4f5f7` / `#f4f5f7` / `#eceef1` | legacy opaque fills |
| `scrim` | `rgba(4,5,7,.62)` | `rgba(12,14,18,.36)` | modal backdrop (ImGui `ModalWindowDimBg`) |

### Lines and fills (translucent `ink`: white on dark, black on light)

| Token | Dark | Light | Use |
|---|---|---|---|
| `ink` | white | black | what the fills below are made of; `setAlpha(t.ink, a)` for custom overlays |
| `glassBorder` (= `cardBorder`) | 7% | 8% | the 1px hairline of every card / panel / the sidebar edge |
| `raisedBorder` | 9% | 9% | the hairline of raised panels and modals |
| `borderHover` | 12% | 14% | a card's hairline on hover (cards with `lift`, or `GlassStyle::elevation`) |
| `hairline` | 6% | 6% | separators, list dividers |
| `border` | 8% | 8% | control outlines, table borders, chips, progress track |
| `inputBorder` / `inputBorderHover` | 8% / 14% | 9% / 16% | input outline |
| `fillSubtle` | 4% | 3.5% | resting chips, badges, tracks, nav hover |
| `fillHover` | 5% | 4% | hover pill (rows, ghost buttons, icon buttons) |
| `fillActive` | 6% | 5.5% | active nav row, selected neutral row (list rows, note list, menus) |
| `fillPressed` | 8% | 7% | pressed overlay |
| `glassHighlight` | white 0% | white 0% | the old inner top highlight, off (still white for code that reads it with `setAlpha`) |

### Text

| Token | Dark | Light | Use |
|---|---|---|---|
| `textPrimary` | `#eeeff1` | `#1b1c1f` | titles, body, values (the user's text colour setting overrides it) |
| `textSecondary` | `#8a8f98` | `#6b6f76` | descriptions, meta, inactive nav labels, icons |
| `textTertiary` | `#5c6068` | `#9a9ea6` | captions, placeholders, small-caps labels, chevrons |
| `onBgText` | `#ffffff` + shadow | `#1b1c1f` | text straight on the background (section 1) |
| `accentText` | accent lifted to 4.5:1 on the card (toward white) | accent darkened to 4.5:1 on white | links, accent icons, accent numbers |
| `accentSoftText` | accentText at 4.6:1 on `accentSoftHover` | same, toward black | text/icons on accent-soft pills |

### Accent (one per theme)

| Token | Dark | Light | Use |
|---|---|---|---|
| `accent` | lead colour, OKLCH L 0.58-0.70, C <= 0.14 | lead colour, OKLCH L 0.45-0.55, C <= 0.15 | primary buttons, progress, toggles, charts, focus |
| `accent2` | `accent` 14% darker | same | the far end of `fillAccentGradient` (charts) |
| `accentContrast` | white where it reaches 3:1 on `accent`, else a dark ink | same | label/icon colour on the accent |
| `accentSoft` / `accentSoftHover` | accent 16% / 24% | accent 12% / 18% | selected chips, accent icon squares, selected options |
| `focusRing` | accent 40% | accent 35% | 2px focus ring outside inputs/selects |

Accent rule (`applyTheme`): the theme's lead colour (its first stop; on the
dark interface a coloured ink for near-white stops like Sakura, a neon ink or
the coloured second stop where the first stop vanishes on a dark panel; on the
light interface the ink or the second stop when the first stop is near-neutral),
then toned in OKLCH so every theme keeps its hue and none shouts. Neutral
themes get a neutral accent: `#e2e4e9` on Dark, `#1f2023` on White. The
per-theme results are in the table in section 1.

### Status

| Token | Dark | Light | Soft variant (`*Soft`) |
|---|---|---|---|
| `danger` | `#eb5757` | `#d93636` | 14% dark / 10% light |
| `success` | `#4cb782` | `#1f8a5b` | 14% / 10% |
| `warning` | `#f2994a` | `#c66a10` | 14% / 12% |

## 3. Radii, shadows, sizes, spacing

| Token | Value | Use |
|---|---|---|
| `radiusXs` | 4 | badges, swatches |
| `radiusSm` | 6 | menu items, icon buttons, icon squares, chips |
| `radiusMd` | 6 | controls: buttons, inputs, selects, segmented, list rows |
| `radiusLg` | 10 | cards, panels |
| `radiusXl` | 12 | modals, the onboarding card |
| popovers / menus / tooltips | 8 / 8 / 6 | `PanelStyle::rounding` default 8 |
| `glassShadowNear` (= `shadowSm`) | 0 1px 2px, black 24% (light 6%) | raised panels |
| `glassShadowFar` (= `shadowMd`) | 0 6px 20px, black 32% (light 10%) | raised panels (popovers, toasts) |
| `shadowLg` | 0 12px 40px, black 48% (light 18%) | modals |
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

`glassPanel(dl, min, max, style)` draws a **flat panel**: the level's surface
(`Card` = `glassTint`, `Raised` = `glassTintRaised`, `Chrome` =
`glassTintChrome`, or `style.tint`; values in section 2, light or dark) and a
1px hairline (`glassBorder`; raised panels `raisedBorder`). No blur, no inner
highlight. `Raised` panels add a small shadow (scaled by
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
| `beginCard/endCard` | flat card (`glassTint`, hairline, radius 10, no shadow); with `lift` the hairline strengthens on hover (no movement). `hoverHighlight` adds a faint fill on hover. `background` replaces the surface. |
| `beginModal` / `confirmDialog` | raised surface, radius 12, `shadowLg`, scrim, 14/600 title, square close button (radius 6), hairline separators, fades and rises 8px. |
| `textInput` | 30px inset (`inputBg`, `inputBorder`), hover border, focus: accent border + 2px `focusRing`. |
| `select`, `iconSelect` | 30px inset trigger, 12px chevron, focus ring while open; menu = raised popover (radius 8, 28px rows, selected `fillActive` + accent check). |
| `toggle` | 34×20, ink 10% (light 12%) track (accent when on), 16px white knob. |
| `segmented` | inset track (2px padding), selected segment `controlBgHover` + hairline, 12.5/500. |
| `tabs` | same idea, equal-width. |
| `tooltip` | raised, radius 6, 12px text. |
| `progressBar` | 4px `border` (ink 8%) track, flat accent fill, 11.5/500 tabular label. |
| `chip` | 24px, radius 6, hairline; selected `accentSoft` + accent hairline. |
| `badge` | 18px, radius 4, tone fill + tone text, 11/500. |
| `emptyState` | a `glassTint` well (so it reads on the background too) with a faint ink fill and a dashed `border` outline. |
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
| `setAlpha(IM_COL32_WHITE, a)` overlays on surfaces (tracks, wells, borders) | `setAlpha(t.ink, a)` or the matching `fill*` / `border*` token |
| `textSecondary` / `textTertiary` text straight on the background | `onBgText` (secondary lines at 75% opacity), `shadow = t.dark` |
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

Check every screen in at least: indigo (dark UI on a bright gradient), white
and yellow (light UI), gold and green (dark UI, dark labels on primary
buttons), midnight, and the animated themes forest (light) and tokyo (dark).
Text on the background, accent labels on their fill and cards over busy scenes
must all read.
