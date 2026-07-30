import type { Gradient } from './types'

// The palest theme in the set. `contrast` is dark for the same reason as
// Yellow — `--accent` becomes near-white, so button text on top of it has to
// stop being white. The sidebar stays readable because it layers its own dark
// scrim over the gradient (see Sidebar.css).
export const white: Gradient = {
  id: 'white',
  name: 'White 🤍',
  stops: ['#ffffff', '#dbe2ea'],
  contrast: '#1f2937',
  kind: 'color',
  decoration: null,
  unlockedBy: null,
  cardTint: '#ffffff'
}
