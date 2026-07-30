// One file per theme (this directory) so adding or tweaking a theme never
// means hunting through a shared switch-statement — each file owns its own
// colors, card tint, and (for effect themes) its animated decoration.
import { indigo } from './indigo'
import { ocean } from './ocean'
import { sunset } from './sunset'
import { pink } from './pink'
import { grape } from './grape'
import { gold } from './gold'
import { yellow } from './yellow'
import { green } from './green'
import { midnight } from './midnight'
import { dark } from './dark'
import { white } from './white'
import { rainbow } from './rainbow'
import { forest } from './forest'
import { doge } from './doge'
import { sakura } from './sakura'
import { underwater } from './underwater'
import { snow } from './snow'
import { summer } from './summer'
import { hacker } from './hacker'
import { antigravity } from './antigravity'
import { aquarium } from './aquarium'
import { blizzard } from './blizzard'
import { spaceinvaders } from './spaceinvaders'
import { flappybird } from './flappybird'
import { pacman } from './pacman'
import { platformer } from './platformer'
import { tokyo } from './tokyo'
import type { Gradient } from './types'

export const THEMES: Gradient[] = [
  indigo,
  ocean,
  sunset,
  pink,
  grape,
  gold,
  yellow,
  green,
  midnight,
  dark,
  white,
  rainbow,
  forest,
  doge,
  sakura,
  underwater,
  snow,
  summer,
  hacker,
  antigravity,
  aquarium,
  blizzard,
  spaceinvaders,
  flappybird,
  pacman,
  platformer,
  tokyo
]

// Themes that used to exist, mapped to their closest surviving replacement.
// `getGradient` resolves through this so a saved setting pointing at a retired
// theme lands somewhere deliberate instead of silently snapping back to the
// default. Rose was dropped for being a near-duplicate of Sunset, which is
// exactly why Sunset is the right landing spot for anyone who had it selected.
export const RETIRED_THEME_IDS: Record<string, string> = {
  rose: 'sunset'
}

export type { Decoration, DecorationProps, Gradient, GradientKind } from './types'
