// Temporary harness: renders one theme Decoration full-screen so it can be
// screenshotted. Pick a theme with ?t=<id>. Not part of the app build.
import { createRoot } from 'react-dom/client'
import './components/DecorationOverlay.css'
import { sakura } from './theme/themes/sakura'
import { forest } from './theme/themes/forest'
import { blizzard } from './theme/themes/blizzard'
import { spaceinvaders } from './theme/themes/spaceinvaders'
import { pacman } from './theme/themes/pacman'
import { flappybird } from './theme/themes/flappybird'
import { platformer } from './theme/themes/platformer'

const ALL = { sakura, forest, blizzard, spaceinvaders, pacman, flappybird, platformer }

const id = (new URLSearchParams(location.search).get('t') ?? 'sakura') as keyof typeof ALL
const theme = ALL[id] ?? sakura
const Decoration = theme.Decoration!

const bg = theme.backgroundCss ?? `linear-gradient(135deg, ${theme.stops[0]}, ${theme.stops[1]})`
document.body.style.margin = '0'
document.body.style.minHeight = '100vh'
document.body.style.background = bg

const t0 = performance.now()
createRoot(document.getElementById('root')!).render(<Decoration tint={theme.contrast} />)
requestAnimationFrame(() => {
  // Reported so the harness can assert on first-paint cost.
  const el = document.createElement('div')
  el.id = 'boot-ms'
  el.textContent = String(Math.round(performance.now() - t0))
  el.style.cssText = 'position:fixed;bottom:2px;right:4px;font:11px monospace;color:#000;opacity:.5'
  document.body.appendChild(el)
})
