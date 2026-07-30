import type { Gradient } from './types'

// Bright lemon yellow, where Gold is a deeper amber that burns into red.
// `contrast` has to be dark here: this is the one palette pale enough that
// white button text on `--accent` would be unreadable.
export const yellow: Gradient = {
  id: 'yellow',
  name: 'Yellow 🍋',
  stops: ['#fde047', '#facc15'],
  contrast: '#422006',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  cardTint: '#fdf3c4'
}
