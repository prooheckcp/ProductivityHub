import type { Gradient } from './types'

// Neutral greys with no colour cast at all — Midnight is the one that drifts
// from slate into indigo, so keeping this strictly achromatic is what makes
// the two read as different themes rather than two versions of one.
export const dark: Gradient = {
  id: 'dark',
  name: 'Dark 🖤',
  stops: ['#374151', '#111827'],
  contrast: '#ffffff',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  cardTint: '#d9dbe0'
}
