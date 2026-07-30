import type { Gradient } from './types'

// The only colour theme that needs `backgroundCss`: a two-stop gradient can't
// hold a spectrum. `stops` still matters — it's what `--accent` /
// `--accent-2` are taken from, so it's set to the two ends of the sweep to keep
// buttons consistent with the background.
export const rainbow: Gradient = {
  id: 'rainbow',
  name: 'Rainbow 🌈',
  stops: ['#ff5f6d', '#7b6bff'],
  contrast: '#ffffff',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  backgroundCss:
    'linear-gradient(135deg, #ff5f6d 0%, #ffa751 18%, #ffe259 34%, #47e891 52%, #35d0ff 68%, #7b6bff 85%, #ff6bd6 100%)',
  cardTint: '#f6e2f2'
}
