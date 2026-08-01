import { createContext, useCallback, useContext, useEffect, useMemo, useState } from 'react'
import type { JSX, ReactNode } from 'react'
import type { LanguageCode } from '@shared/languages'
import { detectSystemLanguage, resolveLanguage } from '@shared/languages'
import { en, type Catalogue } from './locales/en'
import { ja } from './locales/ja'
import { zh } from './locales/zh'
import { pt } from './locales/pt'
import { es } from './locales/es'

const CATALOGUES: Record<LanguageCode, Catalogue> = { en, ja, zh, pt, es }

/** Dotted key into the catalogue, e.g. 'welcome.title'. Typed loosely on
 * purpose: a fully-typed dotted path blows up compile times for little gain,
 * and a missing key is caught by the dev-time warning below plus the fact that
 * every locale is type-checked against `Catalogue`. */
type TranslateKey = string

type Vars = Record<string, string | number>

type I18nContextValue = {
  /** The language actually being rendered. */
  language: LanguageCode
  /** The stored preference: null means "follow the system". */
  preference: LanguageCode | null
  setLanguage: (language: LanguageCode | null) => void
  t: (key: TranslateKey, vars?: Vars) => string
}

const I18nContext = createContext<I18nContextValue | null>(null)

function lookup(catalogue: Catalogue, key: TranslateKey): string | undefined {
  const value = key.split('.').reduce<unknown>((node, part) => {
    if (node && typeof node === 'object' && part in node) return (node as Record<string, unknown>)[part]
    return undefined
  }, catalogue)
  return typeof value === 'string' ? value : undefined
}

function interpolate(template: string, vars?: Vars): string {
  if (!vars) return template
  return template.replace(/\{(\w+)\}/g, (match, name: string) =>
    name in vars ? String(vars[name]) : match
  )
}

type I18nProviderProps = {
  /** The stored setting from AppSettings — null/undefined follows the system. */
  preference: LanguageCode | null
  onChange: (language: LanguageCode | null) => void
  children: ReactNode
}

export function I18nProvider({ preference, onChange, children }: I18nProviderProps): JSX.Element {
  const [systemLanguage, setSystemLanguage] = useState<LanguageCode>(() => detectSystemLanguage())

  // The OS language can change under a running app (rare, but free to support).
  useEffect(() => {
    const onLanguageChange = (): void => setSystemLanguage(detectSystemLanguage())
    window.addEventListener('languagechange', onLanguageChange)
    return () => window.removeEventListener('languagechange', onLanguageChange)
  }, [])

  const language = preference ?? systemLanguage

  // Keeps `lang` accurate for the accessibility tree and for CJK font selection.
  useEffect(() => {
    document.documentElement.lang = language
  }, [language])

  const t = useCallback(
    (key: TranslateKey, vars?: Vars): string => {
      const catalogue = CATALOGUES[language] ?? en
      // Fall back to English rather than rendering a raw key — a user seeing one
      // English string in an otherwise translated UI is a far better failure
      // than one seeing `welcome.title`.
      const template = lookup(catalogue, key) ?? lookup(en, key)
      if (template === undefined) {
        if (import.meta.env.DEV) console.warn(`[i18n] missing translation key: ${key}`)
        return key
      }
      return interpolate(template, vars)
    },
    [language]
  )

  const value = useMemo<I18nContextValue>(
    () => ({ language, preference: preference ?? null, setLanguage: onChange, t }),
    [language, preference, onChange, t]
  )

  return <I18nContext.Provider value={value}>{children}</I18nContext.Provider>
}

export function useI18n(): I18nContextValue {
  const context = useContext(I18nContext)
  if (!context) throw new Error('useI18n must be used inside an I18nProvider')
  return context
}

/** Shorthand for the common case of only needing the translate function. */
export function useT(): (key: TranslateKey, vars?: Vars) => string {
  return useI18n().t
}

export { resolveLanguage }
