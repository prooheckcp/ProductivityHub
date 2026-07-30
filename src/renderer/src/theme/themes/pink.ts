import type { Gradient } from './types'

// Deliberately a true magenta-pink, start to finish. Sunset already owns
// "warm orange fading into pink", so this one never touches orange — that
// overlap is exactly what made the old Rose theme redundant.
export const pink: Gradient = {
  id: 'pink',
  name: 'Pink 🌸',
  stops: ['#ec4899', '#be185d'],
  contrast: '#ffffff',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  cardTint: '#fbd0e4'
}
