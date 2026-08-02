import { useEffect, useState } from 'react'
import type { JSX } from 'react'
import type { GoogleCalendarState } from '@shared/types'
import Modal from '../../components/Modal'
import Button from '../../components/Button'
import { GoogleIcon, RestartIcon } from '../../components/icons'
import './GoogleCalendarModal.css'

type GoogleCalendarModalProps = {
  google: GoogleCalendarState | null
  onClose: () => void
  onConnect: () => void
  onDisconnect: () => void
  onSync: () => void
  onSetCredentials: (clientId: string, clientSecret: string) => void
  onClearCredentials: () => void
}

// One link per setup step. Deep links rather than "go to the console and find
// it": every one of these pages is several clicks deep, and the API-enable page
// in particular is easy to miss entirely — an OAuth client that works fine still
// fails every request until the Calendar API is switched on for the project.
const SETUP_STEPS: { text: JSX.Element; link?: { label: string; url: string } }[] = [
  {
    text: <>Create a project (or pick an existing one).</>,
    link: { label: 'Open console', url: 'https://console.cloud.google.com/projectcreate' }
  },
  {
    text: (
      <>
        Enable the <strong>Google Calendar API</strong> for that project.
      </>
    ),
    link: {
      label: 'Enable API',
      url: 'https://console.cloud.google.com/marketplace/product/google/calendar-json.googleapis.com'
    }
  },
  {
    text: (
      <>
        Create an <strong>OAuth client ID</strong> of type <strong>Desktop app</strong>.
      </>
    ),
    link: { label: 'Open credentials', url: 'https://console.cloud.google.com/apis/credentials' }
  },
  {
    text: (
      <>
        Under <strong>Audience</strong>, press <strong>Publish app</strong>. Left in Testing, Google blocks anyone
        who isn’t on its test-user list.
      </>
    ),
    link: { label: 'Open audience', url: 'https://console.cloud.google.com/auth/audience' }
  },
  { text: <>Paste the client ID and secret below.</> }
]

export function formatLastSynced(ms: number | null): string {
  if (ms === null) return 'Never synced'
  const elapsed = Date.now() - ms
  if (elapsed < 60_000) return 'Synced just now'
  if (elapsed < 3_600_000) return `Synced ${Math.round(elapsed / 60_000)} min ago`
  if (elapsed < 86_400_000) return `Synced ${Math.round(elapsed / 3_600_000)}h ago`
  return `Synced ${new Date(ms).toLocaleDateString()}`
}

export default function GoogleCalendarModal({
  google,
  onClose,
  onConnect,
  onDisconnect,
  onSync,
  onSetCredentials,
  onClearCredentials
}: GoogleCalendarModalProps): JSX.Element {
  // Opens expanded when there's no client to connect with, since setting one up
  // is then the only thing the user can actually do here.
  const [showCredentials, setShowCredentials] = useState(() => google?.configured === false)
  const [clientId, setClientId] = useState('')
  const [clientSecret, setClientSecret] = useState('')

  const status = google?.status
  useEffect(() => {
    if (status === 'error') setShowCredentials(true)
  }, [status])

  const connected = google?.status === 'connected'
  const connecting = google?.status === 'connecting'
  const syncing = google?.syncingSince !== null && google?.syncingSince !== undefined

  return (
    <Modal
      title="Google Calendar"
      width={480}
      onClose={onClose}
      footer={
        <div className="google-modal__footer">
          {connected && (
            <Button variant="danger" onClick={onDisconnect}>
              Disconnect
            </Button>
          )}
          <div className="google-modal__footer-right">
            <Button variant="ghost" onClick={onClose}>
              Close
            </Button>
            {connected && (
              <Button variant="primary" onClick={onSync} disabled={syncing}>
                <RestartIcon size={13} />
                {syncing ? 'Syncing…' : 'Sync now'}
              </Button>
            )}
          </div>
        </div>
      }
    >
      <div className="google-modal">
        {connected ? (
          <>
            <div className="google-modal__status">
              <span className="google-modal__dot google-modal__dot--on" aria-hidden="true" />
              <div>
                <p className="google-modal__account">{google?.account ?? 'Connected'}</p>
                <p className="google-modal__note">{syncing ? 'Syncing…' : formatLastSynced(google?.lastSyncedAt ?? null)}</p>
              </div>
            </div>
            <p className="google-modal__note">
              Your Google events show on the calendar, and events you create on a Google calendar are pushed back up.
              Pick which of them are visible in the sidebar.
            </p>
            <p className="google-modal__note">
              Syncing also runs automatically in the background every few minutes.
            </p>
          </>
        ) : (
          <>
            <p className="google-modal__lead">
              Connect an account to see your Google events here and push the ones you create back up. The calendar
              works fully without it — this only adds syncing.
            </p>

            {google?.configured ? (
              <Button variant="primary" onClick={onConnect} disabled={connecting}>
                <GoogleIcon size={15} />
                {connecting ? 'Waiting for Google…' : 'Connect Google Calendar'}
              </Button>
            ) : (
              <p className="google-modal__note google-modal__note--warn">
                This build ships without a Google OAuth client, so you’ll need to add your own below. It takes a
                couple of minutes and stays on this machine.
              </p>
            )}

            {connecting && (
              <p className="google-modal__note">
                A browser window has opened. Approve access there, then come back — this updates on its own.
              </p>
            )}

            {google?.status === 'error' && google.message && <p className="google-modal__error">{google.message}</p>}
          </>
        )}

        <div className="google-modal__advanced">
          <button type="button" className="google-modal__link" onClick={() => setShowCredentials((prev) => !prev)}>
            {showCredentials ? 'Hide OAuth client setup' : google?.configured ? 'Use my own OAuth client' : 'Set up an OAuth client'}
          </button>

          {showCredentials && (
            <div className="google-modal__credentials">
              <ol className="google-modal__steps">
                {SETUP_STEPS.map(({ text, link }, index) => (
                  <li key={index} className="google-modal__step">
                    <span>{text}</span>
                    {link && (
                      <button
                        type="button"
                        className="google-modal__step-link"
                        onClick={() => void window.api.system.openExternal(link.url)}
                      >
                        {link.label}
                      </button>
                    )}
                  </li>
                ))}
              </ol>
              <p className="google-modal__note">
                Credentials are stored encrypted on this machine only, using your OS keychain. No redirect URI needs
                registering.
              </p>
              <p className="google-modal__note">
                Publishing leaves the app <strong>unverified</strong>, so the first sign-in shows a “Google hasn’t
                verified this app” screen — choose <strong>Advanced → Go to Shiba Track</strong>. That’s expected for
                a client you made for yourself, and it only appears once. Verification is Google’s review process for
                apps handing out access to strangers, which this isn’t.
              </p>
              <input
                className="google-modal__input"
                value={clientId}
                onChange={(changeEvent) => setClientId(changeEvent.target.value)}
                placeholder="Client ID"
                spellCheck={false}
              />
              <input
                className="google-modal__input"
                value={clientSecret}
                onChange={(changeEvent) => setClientSecret(changeEvent.target.value)}
                placeholder="Client secret"
                type="password"
                spellCheck={false}
              />
              <div className="google-modal__credential-actions">
                <div className="google-modal__footer-right">
                  {google?.customCredentials && (
                    <Button variant="ghost" onClick={onClearCredentials}>
                      Remove
                    </Button>
                  )}
                  <Button
                    variant="secondary"
                    onClick={() => {
                      onSetCredentials(clientId, clientSecret)
                      setClientId('')
                      setClientSecret('')
                    }}
                    disabled={!clientId.trim()}
                  >
                    Save
                  </Button>
                </div>
              </div>
            </div>
          )}
        </div>
      </div>
    </Modal>
  )
}
