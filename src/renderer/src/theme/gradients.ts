// Public API for the rest of the app — the actual theme definitions live one
// file per theme under ./themes/.
import { RETIRED_THEME_IDS, THEMES } from './themes'

export type { Decoration, DecorationProps, Gradient, GradientKind } from './themes'

export const GRADIENTS = THEMES
export const COLOR_GRADIENTS = GRADIENTS.filter((g) => g.kind === 'color')
export const EFFECT_GRADIENTS = GRADIENTS.filter((g) => g.kind === 'effect')

export const DEFAULT_GRADIENT_ID = 'indigo'

/** The id a saved setting should actually resolve to — following the retirement
 * map so a removed theme lands on its chosen successor rather than the default. */
export function resolveGradientId(id: string): string {
  return RETIRED_THEME_IDS[id] ?? id
}

export function getGradient(id: string) {
  const resolved = resolveGradientId(id)
  return GRADIENTS.find((gradient) => gradient.id === resolved) ?? GRADIENTS[0]
}

export function isGradientUnlocked(
  gradient: (typeof GRADIENTS)[number],
  unlockedAchievementIds: ReadonlySet<string>
): boolean {
  return gradient.unlockedBy === null || unlockedAchievementIds.has(gradient.unlockedBy)
}
