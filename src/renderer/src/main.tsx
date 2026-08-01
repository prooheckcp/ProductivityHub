import React from 'react'
import ReactDOM from 'react-dom/client'
import type { JSX, ReactNode } from 'react'
import AuthGate from './auth/AuthGate'
import { AuthProvider } from './auth/AuthContext'
import { ProfileProvider } from './auth/ProfileContext'
import { ThemeProvider, useTheme } from './theme/ThemeContext'
import { I18nProvider } from './i18n/I18nContext'
import './styles/global.css'

// Bridges the language preference out of settings (owned by ThemeProvider, which
// already loads and persists AppSettings) into the i18n provider. It lives here
// rather than inside i18n/ so the translation layer never has to know the theme
// layer exists.
function I18nBridge({ children }: { children: ReactNode }): JSX.Element {
  const { settings, setLanguage } = useTheme()
  return (
    <I18nProvider preference={settings.language} onChange={setLanguage}>
      {children}
    </I18nProvider>
  )
}

ReactDOM.createRoot(document.getElementById('root') as HTMLElement).render(
  <React.StrictMode>
    <ThemeProvider>
      <I18nBridge>
        <AuthProvider>
          <ProfileProvider>
            <AuthGate />
          </ProfileProvider>
        </AuthProvider>
      </I18nBridge>
    </ThemeProvider>
  </React.StrictMode>
)
