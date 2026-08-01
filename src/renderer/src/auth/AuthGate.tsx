import type { JSX } from 'react'
import { HashRouter } from 'react-router-dom'
import App from '../App'
import ConfirmDialog from '../components/ConfirmDialog'
import WelcomeScreen from '../onboarding/WelcomeScreen'
import { useT } from '../i18n/I18nContext'
import { useAuth } from './AuthContext'
import { useProfile } from './ProfileContext'
import LoginScreen from './LoginScreen'
import './LoginScreen.css'

// Decides what the main window renders: a brief splash while the persisted
// session/identity resolves, the login screen when sign-in is needed, the
// welcome flow for a brand-new account, or the full app.
export default function AuthGate(): JSX.Element {
  const t = useT()
  const { status, uploadPromptOpen, resolveUploadPrompt } = useAuth()
  const { needsOnboarding } = useProfile()

  // The first-login "upload local data?" prompt can appear over any state.
  const prompt = uploadPromptOpen ? (
    <ConfirmDialog
      title={t('auth.uploadPromptTitle')}
      description={t('auth.uploadPromptBody')}
      confirmLabel={t('auth.upload')}
      danger={false}
      onConfirm={() => resolveUploadPrompt(true)}
      onCancel={() => resolveUploadPrompt(false)}
    />
  ) : null

  if (status === 'loading') {
    return (
      <div className="login" aria-busy="true">
        {prompt}
      </div>
    )
  }

  if (status === 'needs-auth') {
    return (
      <>
        <LoginScreen />
        {prompt}
      </>
    )
  }

  // A brand-new account collects language, username, picture and country before
  // the app itself is reachable. Guests never see this: they have no profile
  // row, so `needsOnboarding` stays false for them.
  if (status === 'authenticated' && needsOnboarding) {
    return (
      <>
        <WelcomeScreen />
        {prompt}
      </>
    )
  }

  return (
    <>
      <HashRouter>
        <App />
      </HashRouter>
      {prompt}
    </>
  )
}
