// Shared input gating for the playable background themes.
//
// The decoration layer sits at `z-index: -1` with `pointer-events: none`, so it
// never receives events itself — the playable themes listen on `window` instead.
// That means a click on a real button, card or nav link also reached the game:
// pressing "Start timer" fired the cannon and yanked Flappy Bird off autopilot.
//
// A pointer event only counts as touching the wallpaper when it landed on
// layout chrome — the page padding, the scroll area, the body — and not on any
// actual interface. Rather than enumerate every background container (there are
// many, and pages add more), this asks the inverse question: did the event land
// on, or inside, something that is clearly UI?

const UI_SELECTOR = [
  // natively interactive
  'button',
  'a',
  'input',
  'textarea',
  'select',
  'label',
  'summary',
  '[contenteditable="true"]',
  // ARIA-interactive
  '[role="button"]',
  '[role="tab"]',
  '[role="link"]',
  '[role="menuitem"]',
  '[role="checkbox"]',
  '[role="switch"]',
  // app surfaces that sit on top of the wallpaper
  '.card',
  '.sidebar',
  '.modal-overlay',
  '.modal-panel',
  '.confirm-dialog',
  '.floating-widgets',
  '.page-header',
  '.empty-state',
  // anything that opts out explicitly
  '[data-background-ignore]'
].join(',')

/**
 * True when a pointer event landed on the themed background rather than on the
 * app's own interface. Events with no element target (the document itself)
 * count as background.
 */
export function isBackgroundEvent(event: Event): boolean {
  const target = event.target
  if (!(target instanceof Element)) return true
  return target.closest(UI_SELECTOR) === null
}
