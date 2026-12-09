# Reskin brief: a modern look, same layout

The owner wants the native app reskinned "to look like a modern app" while
**keeping the layout** (same screens, same regions, same navigation, same
controls in the same places), and better-looking backgrounds, including the
animated ones. The 1:1-with-Electron rule from Wave C no longer applies to
looks; it still applies to layout and behaviour.

Read `native/ARCHITECTURE.md` (safety rules still apply: never touch the real
data folder or `/Applications/Shiba Track.app`, never capture the screen, no
state-changing git, build only in your own `native/build/<you>`, `-j3`).
Always pass `-ApplePersistenceIgnoreState YES` to screenshot runs, and after any
run of a bundle in your build dir run
`/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -u "<bundle path>"`.

## Update: dark mode on every theme

The owner then asked for "a dark mode modern application" while keeping the
app as it is. The app is now dark on **every** theme (Linear / Raycast / Arc /
Vercel in dark mode): graphite glass, hairline white borders, light cool-grey
text; each theme keeps its accent and its hues as deep glows on a near-black
wallpaper; bright animated scenes get a night grade. `tokens().dark` is always
true. The light-chrome numbers in "Direction" below are historical; the current
values and rules are in `native/DESIGN.md` sections 1-2. Layout, controls,
navigation, theme ids and saved settings did not change.

## Direction

Think current macOS apps and tools like Linear, Raycast, Arc: calm, crisp, with
depth from light and translucency rather than heavy borders.

- **Glass surfaces.** Cards, the sidebar, modals, popovers, toasts and the
  overlay cards are frosted glass: the background behind them blurred, then a
  tint (light themes: white ~60-72%; dark themes: near-black ~45-60%), a 1px
  inner top highlight (white ~45%), a hairline outer border (black ~6-8% on
  light, white ~10% on dark), radius 14-16, and soft layered shadows
  (e.g. 0 1px 2px / 6% + 0 10px 30px / 10%). Real blur, not just transparency.
- **Sidebar** floats: inset ~10px from the window edges with rounded corners,
  same width and same items in the same order. Active item: soft accent-tinted
  pill with a slightly stronger icon; hover: subtle neutral pill.
- **Typography.** SF Pro (system) with a clear scale: page title ~28/700 with
  slight negative tracking; section titles 15-16/600; body 13.5/400; secondary
  text muted; small caps labels 11/600 with positive tracking. Add letter-spacing
  support to the text renderer so tracking is real. Tabular figures for timers
  and stats where the font supports it.
- **Controls.** Buttons 32-34px, radius 10: primary = accent with a faint top
  sheen and inner highlight, hover brightens, press darkens; secondary = glass;
  ghost = text with hover pill. Inputs/selects: sunken glass, 1px border, focus
  ring = 3px accent at ~30% alpha. Toggles, segmented controls, tabs, progress
  bars, chips and badges restyled to match. Icons: consistent weight.
- **Motion.** Short (120-180ms) eased transitions on hover/press/open, only
  rendering while a transition runs (render-on-demand stays: zero frames when
  idle).
- **Colour.** Keep each theme's accent. Cooler, more neutral greys. Good
  contrast (text on glass must stay readable on every theme, including the
  effect themes).

## Backgrounds

- **Colour themes**: from flat two-stop gradients to rich "mesh/aurora"
  backgrounds: a base gradient plus 3-4 large soft radial colour fields in the
  theme's hues, a gentle vignette, and fine film grain (a small static noise
  texture, ~3% opacity, tiled). Static: no animation, no idle cost. Rendered
  once into a cached texture at window size (re-rendered on theme change/resize);
  that texture is also the glass blur source.
- **Animated themes**: keep each scene's concept, entities and interactivity,
  and make them look better: depth (parallax layers, atmospheric colour), soft
  light (pre-rendered glow sprites instead of many rings, which is also cheaper),
  smoother motion and easing, cleaner anti-aliased shapes, colours graded to
  sit well under the glass UI. Do not raise CPU; lower it where you can.

## Ownership (two agents in phase 1, screen agents in phase 2)

- **design-system** (phase 1): tokens and style in `ui/src/theme.cpp`
  (everything except the gradient table and the background drawing functions),
  `ui/include/shiba/ui/{theme,draw,text,fonts,anim,widgets}.hpp` and their
  sources, `ui/src/widgets/**`, `ui/src/app_layout.cpp`, the glass system (new
  `ui/src/glass.cpp` + `ui/include/shiba/ui/glass.hpp`), and render-pass hooks in
  `app/src/main.cpp`. Writes `native/DESIGN.md`: the exact tokens and recipes
  (with code snippets) that phase 2 agents apply to every screen.
- **backgrounds** (phase 1): the gradient table and background drawing (move
  them out of `theme.cpp` into a new `ui/src/backgrounds.cpp`, keeping the
  `drawAppBackground` / `drawSidebarBackground` signatures), `ui/src/themes/**`,
  `ui/src/theme_scenes.cpp`, `ui/include/shiba/ui/theme_scenes.hpp`.
  Contract with design-system: the glass system gets the background by calling
  `drawAppBackground(dl, min, max)` into its own target; the scene layer stays
  part of that call.
- **phase 2 screen agents**: apply `DESIGN.md` to the screens they are given
  (replace hard-coded colours/radii/shadows with tokens and recipes, adopt the
  glass card, new controls and type scale), without changing layout.

## Checking

Screenshot mode against a scratch copy of the real data:
`cp -R /private/tmp/claude-501/shiba-core-data/userData /private/tmp/claude-501/shiba-<you>/userData`,
then `SHIBA_HEARTBEAT_PORT=0 SHIBA_USER_DATA_DIR=... SHIBA_SCREENSHOT=out.png
SHIBA_ROUTE=/ SHIBA_THEME=<id> "build/<you>/app/Shiba Track.app/Contents/MacOS/Shiba Track" -ApplePersistenceIgnoreState YES`.
Look at every PNG you make. Check indigo, white (graphite), green (light accent,
dark button labels), midnight, a graded effect theme (sakura or forest) and an
ungraded one (tokyo). Measure idle CPU stays ~0% and theme-scene CPU does not rise, without
showing a window: `SHIBA_BENCH_OFFSCREEN=1` runs the normal loop in a hidden,
background-app window (no focus steal).
