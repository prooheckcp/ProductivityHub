import { useEffect, useMemo, useRef, useState } from 'react'
import type { ChangeEvent, JSX } from 'react'
import { LANGUAGES, type LanguageCode } from '@shared/languages'
import { COUNTRIES, countryFlag, resolveCountry } from '@shared/countries'
import { randomUsername } from '@shared/usernames'
import type { FontChoice } from '@shared/types'
import Button from '../components/Button'
import { AVATAR_TEMPLATES, templateToken } from '../assets/avatarTemplates'
import { useProfile } from '../auth/ProfileContext'
import { useI18n } from '../i18n/I18nContext'
import { useTheme, FONT_LABELS, FONT_STACKS } from '../theme/ThemeContext'
import { COLOR_GRADIENTS } from '../theme/gradients'
import { CheckIcon, ImageIcon } from '../components/icons'
import logo from '../assets/logo.png'
import './WelcomeScreen.css'

const STEPS = ['language', 'username', 'avatar', 'country', 'customize'] as const
type Step = (typeof STEPS)[number]

const FONT_CHOICES: FontChoice[] = ['system', 'serif', 'rounded', 'mono', 'comic', 'arial']

/**
 * Shown once, right after an account is created, to collect the four things a
 * profile needs. Language comes first on purpose: every subsequent step is then
 * shown in the language the user just picked, so someone whose system locale
 * wasn't detected correctly isn't stuck reading a language they don't speak.
 */
export default function WelcomeScreen(): JSX.Element {
  const { t, language, setLanguage } = useI18n()
  const { completeOnboarding, uploadAvatar } = useProfile()
  const { settings, setBackgroundGradient, setFont } = useTheme()

  const [stepIndex, setStepIndex] = useState(0)
  // Drives which way the step content slides in. Kept separate from stepIndex
  // because the animation depends on the direction of travel, not the value.
  const [direction, setDirection] = useState<'forward' | 'back'>('forward')
  const [username, setUsername] = useState(() => randomUsername())
  const [avatarIndex, setAvatarIndex] = useState<number>(() => Math.floor(Math.random() * AVATAR_TEMPLATES.length))
  // The picked file is held, not uploaded, until Finish — nobody should end up
  // with an orphaned upload because they backed out of the flow. The preview is
  // an object URL over the same file.
  const [avatarFile, setAvatarFile] = useState<File | null>(null)
  const [avatarPreviewUrl, setAvatarPreviewUrl] = useState<string | null>(null)
  const [country, setCountry] = useState<string | null>(null)
  const [countryDetected, setCountryDetected] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const [saving, setSaving] = useState(false)
  const fileInputRef = useRef<HTMLInputElement>(null)

  const step: Step = STEPS[stepIndex]

  // Pre-fill the country from OS locale → IP, exactly as the old auto-detect
  // did, but as an editable default rather than something saved behind the
  // user's back.
  useEffect(() => {
    let cancelled = false
    void (async () => {
      const detected = await resolveCountry()
      if (cancelled || !detected) return
      setCountry((current) => current ?? detected)
      setCountryDetected(true)
    })()
    return () => {
      cancelled = true
    }
  }, [])

  const sortedCountries = useMemo(
    () => [...COUNTRIES].sort((a, b) => a.name.localeCompare(b.name)),
    []
  )

  function goNext(): void {
    setError(null)
    if (step === 'username' && username.trim().length === 0) {
      setError(t('welcome.usernameEmpty'))
      return
    }
    setDirection('forward')
    setStepIndex((index) => Math.min(STEPS.length - 1, index + 1))
  }

  function goBack(): void {
    setError(null)
    setDirection('back')
    setStepIndex((index) => Math.max(0, index - 1))
  }

  function onPickFile(event: ChangeEvent<HTMLInputElement>): void {
    const file = event.target.files?.[0]
    if (!file) return
    setAvatarFile(file)
    setAvatarPreviewUrl((previous) => {
      if (previous) URL.revokeObjectURL(previous)
      return URL.createObjectURL(file)
    })
  }

  async function finish(): Promise<void> {
    setSaving(true)
    setError(null)

    // A chosen template is stored as a token; a real picture has to go to
    // storage first so the profile row holds a URL rather than the image itself.
    let avatarUrl: string | null = templateToken(avatarIndex)
    if (avatarFile) {
      const upload = await uploadAvatar(avatarFile)
      if (upload.error) {
        setSaving(false)
        setError(upload.error)
        return
      }
      avatarUrl = upload.url
    }

    const result = await completeOnboarding({ username: username.trim(), avatarUrl, country })
    setSaving(false)
    if (!result.error) return
    if (result.error === 'taken') {
      setError(t('welcome.usernameTaken'))
      setDirection('back')
      setStepIndex(STEPS.indexOf('username'))
    } else if (result.error === 'empty') {
      setError(t('welcome.usernameEmpty'))
      setDirection('back')
      setStepIndex(STEPS.indexOf('username'))
    } else {
      setError(result.error)
    }
  }

  const avatarPreview = avatarPreviewUrl ?? AVATAR_TEMPLATES[avatarIndex]

  return (
    <div className="welcome">
      <div className="welcome__card">
        <header className="welcome__header">
          <img src={logo} alt="" className="welcome__logo" />
          <h1 className="welcome__title">{t('welcome.title')}</h1>
          <p className="welcome__subtitle">{t('welcome.subtitle')}</p>
        </header>

        {/* Each pip is a track with a fill that scales from 0 → 1, so reaching a
            step animates its bar filling rather than snapping to solid. Going
            back drains it again, by the same transition in reverse. */}
        <div className="welcome__progress" aria-hidden="true">
          {STEPS.map((name, index) => (
            <span key={name} className="welcome__pip">
              <span
                className={'welcome__pip-fill' + (index <= stepIndex ? ' welcome__pip-fill--on' : '')}
                style={{ transitionDelay: index === stepIndex ? '80ms' : '0ms' }}
              />
            </span>
          ))}
        </div>
        <p className="welcome__step-count">
          {t('welcome.stepOf', { current: stepIndex + 1, total: STEPS.length })}
        </p>

        {/* Keying on the step name restarts the entrance animation on every
            change; the direction attribute picks which way it slides in. */}
        <div className="welcome__body" key={step} data-direction={direction}>
          {step === 'language' && (
            <>
              <h2 className="welcome__step-title">{t('welcome.languageStep')}</h2>
              <p className="welcome__help">{t('welcome.languageHelp')}</p>
              <div className="welcome__languages">
                {LANGUAGES.map((option) => (
                  <button
                    key={option.code}
                    type="button"
                    className={
                      'welcome__language' + (option.code === language ? ' welcome__language--active' : '')
                    }
                    onClick={() => setLanguage(option.code as LanguageCode)}
                  >
                    <span className="welcome__language-flag">{option.flag}</span>
                    <span className="welcome__language-name">{option.nativeName}</span>
                  </button>
                ))}
              </div>
            </>
          )}

          {step === 'username' && (
            <>
              <h2 className="welcome__step-title">{t('welcome.usernameStep')}</h2>
              <p className="welcome__help">{t('welcome.usernameHelp')}</p>
              <div className="welcome__username-row">
                <input
                  className="welcome__input"
                  value={username}
                  onChange={(event) => setUsername(event.target.value)}
                  placeholder={t('welcome.usernamePlaceholder')}
                  maxLength={32}
                  autoFocus
                  onKeyDown={(event) => {
                    if (event.key === 'Enter') goNext()
                  }}
                />
                <Button variant="secondary" onClick={() => setUsername(randomUsername())}>
                  {t('welcome.usernameShuffle')}
                </Button>
              </div>
            </>
          )}

          {step === 'avatar' && (
            <>
              <h2 className="welcome__step-title">{t('welcome.avatarStep')}</h2>
              <p className="welcome__help">{t('welcome.avatarHelp')}</p>
              <div className="welcome__avatar-preview">
                <img src={avatarPreview} alt="" />
              </div>
              <div className="welcome__avatars">
                {AVATAR_TEMPLATES.map((src, index) => (
                  <button
                    key={src}
                    type="button"
                    className={
                      'welcome__avatar' +
                      (!avatarPreviewUrl && index === avatarIndex ? ' welcome__avatar--active' : '')
                    }
                    onClick={() => {
                      setAvatarIndex(index)
                      setAvatarFile(null)
                      setAvatarPreviewUrl((previous) => {
                        if (previous) URL.revokeObjectURL(previous)
                        return null
                      })
                    }}
                  >
                    <img src={src} alt="" />
                  </button>
                ))}
              </div>
              <input
                ref={fileInputRef}
                type="file"
                accept="image/*"
                hidden
                onChange={onPickFile}
              />
              <Button
                variant="secondary"
                className="welcome__upload"
                onClick={() => fileInputRef.current?.click()}
              >
                <ImageIcon size={16} />
                <span>{t('welcome.avatarUpload')}</span>
              </Button>
            </>
          )}

          {step === 'country' && (
            <>
              <h2 className="welcome__step-title">{t('welcome.countryStep')}</h2>
              <p className="welcome__help">{t('welcome.countryHelp')}</p>
              <div className="welcome__select-wrap">
                <select
                  className="welcome__select"
                  value={country ?? ''}
                  onChange={(event) => setCountry(event.target.value || null)}
                >
                  <option value="">{t('welcome.countryNone')}</option>
                  {sortedCountries.map((option) => (
                    <option key={option.code} value={option.code}>
                      {countryFlag(option.code)} {option.name}
                    </option>
                  ))}
                </select>
              </div>
              {countryDetected && country && (
                <p className="welcome__help">{t('welcome.countryDetected')}</p>
              )}
            </>
          )}

          {step === 'customize' && (
            <>
              <h2 className="welcome__step-title">{t('welcome.customizeStep')}</h2>
              <p className="welcome__help">{t('welcome.customizeHelp')}</p>

              {/* Only the static themes: the animated ones are achievement
                  rewards, and a picker full of locked swatches is a worse first
                  impression than a small set that all work. Picking one applies
                  it immediately, so the card behind updates as a live preview. */}
              <p className="welcome__field-label">{t('welcome.customizeTheme')}</p>
              <div className="welcome__themes">
                {COLOR_GRADIENTS.map((gradient) => {
                  const active = gradient.id === settings.backgroundGradient
                  return (
                    <button
                      key={gradient.id}
                      type="button"
                      className={'welcome__theme' + (active ? ' welcome__theme--active' : '')}
                      style={{
                        background:
                          gradient.backgroundCss ??
                          `linear-gradient(135deg, ${gradient.stops[0]}, ${gradient.stops[1]})`
                      }}
                      title={gradient.name}
                      aria-label={gradient.name}
                      aria-pressed={active}
                      onClick={() => setBackgroundGradient(gradient.id)}
                    >
                      {active && (
                        <span className="welcome__theme-check" style={{ color: gradient.contrast }}>
                          <CheckIcon size={14} />
                        </span>
                      )}
                    </button>
                  )
                })}
              </div>

              <p className="welcome__field-label">{t('welcome.customizeFont')}</p>
              <div className="welcome__fonts">
                {FONT_CHOICES.map((font) => (
                  <button
                    key={font}
                    type="button"
                    className={'welcome__font' + (settings.font === font ? ' welcome__font--active' : '')}
                    style={{ fontFamily: FONT_STACKS[font] }}
                    onClick={() => setFont(font)}
                  >
                    {FONT_LABELS[font]}
                  </button>
                ))}
              </div>
            </>
          )}
        </div>

        {error && <p className="welcome__error">{error}</p>}

        <footer className="welcome__footer">
          {stepIndex > 0 ? (
            <Button variant="secondary" className="welcome__btn" onClick={goBack} disabled={saving}>
              {t('common.back')}
            </Button>
          ) : (
            <span />
          )}
          {stepIndex === STEPS.length - 1 ? (
            <Button
              variant="primary"
              className="welcome__btn welcome__btn--cta"
              onClick={() => void finish()}
              disabled={saving}
            >
              {saving ? t('welcome.finishing') : t('welcome.getStarted')}
            </Button>
          ) : (
            <Button
              variant="primary"
              className="welcome__btn welcome__btn--cta"
              onClick={goNext}
              disabled={saving}
            >
              {t('common.next')}
            </Button>
          )}
        </footer>
      </div>
    </div>
  )
}
