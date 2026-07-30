import type { Gradient } from './types'

// Green all the way down, unlike Forest — which is an animated scene that
// crosses from green into sky blue.
export const green: Gradient = {
  id: 'green',
  name: 'Green 🌿',
  stops: ['#22c55e', '#15803d'],
  contrast: '#ffffff',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  cardTint: '#cdeed9'
}
