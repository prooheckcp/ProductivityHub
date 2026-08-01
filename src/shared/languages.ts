// The languages the UI is available in. Kept in `shared` because both the main
// process (settings storage) and the renderer (the actual translation) need the
// codes, and neither should own the list.

export type LanguageCode = 'en' | 'ja' | 'zh' | 'pt' | 'es'

export type Language = {
  code: LanguageCode
  /** Name in English, for anywhere that has to stay legible to us. */
  name: string
  /** Name in its own language — what the picker actually shows, because
   * someone who only reads Japanese can't find "Japanese" in a list. */
  nativeName: string
  flag: string
}

export const LANGUAGES: Language[] = [
  { code: 'en', name: 'English', nativeName: 'English', flag: '🇬🇧' },
  { code: 'ja', name: 'Japanese', nativeName: '日本語', flag: '🇯🇵' },
  { code: 'zh', name: 'Mandarin', nativeName: '中文', flag: '🇨🇳' },
  { code: 'pt', name: 'Portuguese', nativeName: 'Português', flag: '🇵🇹' },
  { code: 'es', name: 'Spanish', nativeName: 'Español', flag: '🇪🇸' }
]

export const DEFAULT_LANGUAGE: LanguageCode = 'en'

const SUPPORTED = new Set<string>(LANGUAGES.map((language) => language.code))

export function isSupportedLanguage(value: string | null | undefined): value is LanguageCode {
  return !!value && SUPPORTED.has(value)
}

/**
 * The app language implied by the OS/browser locale, or English when the system
 * language isn't one we ship.
 *
 * Only the primary subtag is considered: `ja-JP` → `ja`, `pt-BR` → `pt`. Chinese
 * is the exception worth noting — every variant (`zh-Hans`, `zh-TW`, `zh-HK`)
 * collapses to our single `zh`, since we ship one Mandarin translation rather
 * than separate simplified/traditional ones.
 */
export function detectSystemLanguage(): LanguageCode {
  const candidates = [...(navigator.languages ?? []), navigator.language]
  for (const tag of candidates) {
    if (!tag) continue
    const primary = tag.toLowerCase().split(/[-_]/)[0]
    if (isSupportedLanguage(primary)) return primary
  }
  return DEFAULT_LANGUAGE
}

/** The language to actually render in: an explicit choice wins, otherwise the
 * system's, otherwise English. `null` is stored for "follow the system". */
export function resolveLanguage(setting: string | null | undefined): LanguageCode {
  if (isSupportedLanguage(setting)) return setting
  return detectSystemLanguage()
}
