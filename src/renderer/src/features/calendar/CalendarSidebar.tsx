import { useState } from 'react'
import type { JSX } from 'react'
import type { CalendarCollection, GoogleCalendarState } from '@shared/types'
import { CALENDAR_COLORS, CALENDAR_COLOR_KEYS, DEFAULT_CALENDAR_COLOR, calendarColorHex } from '@shared/calendarColors'
import Button from '../../components/Button'
import { AlarmIcon, CheckIcon, GoogleIcon, PlusIcon, RestartIcon, TrashIcon } from '../../components/icons'
import { LOCAL_DEFAULT_CALENDAR_ID } from './constants'
import './CalendarSidebar.css'

type CalendarSidebarProps = {
  calendars: CalendarCollection[]
  google: GoogleCalendarState | null
  showAlarms: boolean
  onToggleAlarms: (show: boolean) => void
  onToggleVisible: (calendar: CalendarCollection, visible: boolean) => void
  onChangeColor: (calendar: CalendarCollection, color: string) => void
  onCreateCalendar: (name: string, color: string) => void
  onDeleteCalendar: (calendar: CalendarCollection) => void
  onConnect: () => void
  onDisconnect: () => void
  onSync: () => void
  onSetCredentials: (clientId: string, clientSecret: string) => void
  onClearCredentials: () => void
}

const CREDENTIALS_HELP_URL = 'https://console.cloud.google.com/apis/credentials'

function formatLastSynced(ms: number | null): string {
  if (ms === null) return 'Never synced'
  const elapsed = Date.now() - ms
  if (elapsed < 60_000) return 'Synced just now'
  if (elapsed < 3_600_000) return `Synced ${Math.round(elapsed / 60_000)} min ago`
  if (elapsed < 86_400_000) return `Synced ${Math.round(elapsed / 3_600_000)}h ago`
  return `Synced ${new Date(ms).toLocaleDateString()}`
}

function CalendarRow({
  calendar,
  onToggleVisible,
  onChangeColor,
  onDelete
}: {
  calendar: CalendarCollection
  onToggleVisible: (visible: boolean) => void
  onChangeColor: (color: string) => void
  onDelete: (() => void) | null
}): JSX.Element {
  const [pickingColor, setPickingColor] = useState(false)

  return (
    <li className="calendar-sidebar__row">
      <button
        type="button"
        className={'calendar-sidebar__check' + (calendar.visible ? ' calendar-sidebar__check--on' : '')}
        style={{ ['--calendar-color' as string]: calendarColorHex(calendar.color) }}
        onClick={() => onToggleVisible(!calendar.visible)}
        aria-pressed={calendar.visible}
        aria-label={calendar.visible ? `Hide ${calendar.name}` : `Show ${calendar.name}`}
      >
        {calendar.visible && <CheckIcon size={11} />}
      </button>

      <button
        type="button"
        className="calendar-sidebar__name"
        onClick={() => setPickingColor((prev) => !prev)}
        title="Change colour"
      >
        <span className="calendar-sidebar__name-text">{calendar.name}</span>
        {calendar.readOnly && <span className="calendar-sidebar__tag">View only</span>}
      </button>

      {onDelete && (
        <button type="button" className="calendar-sidebar__delete" onClick={onDelete} aria-label="Delete calendar">
          <TrashIcon size={13} />
        </button>
      )}

      {pickingColor && (
        <div className="calendar-sidebar__colors">
          {CALENDAR_COLOR_KEYS.map((key) => (
            <button
              key={key}
              type="button"
              className={'calendar-sidebar__color' + (calendar.color === key ? ' calendar-sidebar__color--active' : '')}
              style={{ background: CALENDAR_COLORS[key].hex }}
              title={CALENDAR_COLORS[key].label}
              onClick={() => {
                onChangeColor(key)
                setPickingColor(false)
              }}
            />
          ))}
        </div>
      )}
    </li>
  )
}

export default function CalendarSidebar({
  calendars,
  google,
  showAlarms,
  onToggleAlarms,
  onToggleVisible,
  onChangeColor,
  onCreateCalendar,
  onDeleteCalendar,
  onConnect,
  onDisconnect,
  onSync,
  onSetCredentials,
  onClearCredentials
}: CalendarSidebarProps): JSX.Element {
  const [adding, setAdding] = useState(false)
  const [newName, setNewName] = useState('')
  const [newColor, setNewColor] = useState<string>(DEFAULT_CALENDAR_COLOR)
  const [showCredentials, setShowCredentials] = useState(false)
  const [clientId, setClientId] = useState('')
  const [clientSecret, setClientSecret] = useState('')

  const localCalendars = calendars.filter((calendar) => calendar.source === 'local')
  const googleCalendars = calendars.filter((calendar) => calendar.source === 'google')
  const syncing = google?.syncingSince !== null && google?.syncingSince !== undefined

  function submitNewCalendar(): void {
    if (!newName.trim()) return
    onCreateCalendar(newName, newColor)
    setNewName('')
    setNewColor(DEFAULT_CALENDAR_COLOR)
    setAdding(false)
  }

  return (
    <aside className="calendar-sidebar">
      <section className="calendar-sidebar__section">
        <h2 className="calendar-sidebar__title">My calendars</h2>
        <ul className="calendar-sidebar__list">
          {localCalendars.map((calendar) => (
            <CalendarRow
              key={calendar.id}
              calendar={calendar}
              onToggleVisible={(visible) => onToggleVisible(calendar, visible)}
              onChangeColor={(color) => onChangeColor(calendar, color)}
              // The bootstrap calendar stays: it's the guaranteed home for a new
              // event when nothing else exists.
              onDelete={calendar.id === LOCAL_DEFAULT_CALENDAR_ID ? null : () => onDeleteCalendar(calendar)}
            />
          ))}
        </ul>

        {adding ? (
          <div className="calendar-sidebar__add-form">
            <input
              className="calendar-sidebar__input"
              value={newName}
              onChange={(changeEvent) => setNewName(changeEvent.target.value)}
              onKeyDown={(keyEvent) => {
                if (keyEvent.key === 'Enter') submitNewCalendar()
                if (keyEvent.key === 'Escape') setAdding(false)
              }}
              placeholder="Calendar name"
              autoFocus
            />
            <div className="calendar-sidebar__colors calendar-sidebar__colors--inline">
              {CALENDAR_COLOR_KEYS.map((key) => (
                <button
                  key={key}
                  type="button"
                  className={'calendar-sidebar__color' + (newColor === key ? ' calendar-sidebar__color--active' : '')}
                  style={{ background: CALENDAR_COLORS[key].hex }}
                  title={CALENDAR_COLORS[key].label}
                  onClick={() => setNewColor(key)}
                />
              ))}
            </div>
            <div className="calendar-sidebar__add-actions">
              <Button variant="ghost" onClick={() => setAdding(false)}>
                Cancel
              </Button>
              <Button variant="primary" onClick={submitNewCalendar}>
                Add
              </Button>
            </div>
          </div>
        ) : (
          <button type="button" className="calendar-sidebar__add" onClick={() => setAdding(true)}>
            <PlusIcon size={13} />
            Add calendar
          </button>
        )}
      </section>

      <section className="calendar-sidebar__section">
        <h2 className="calendar-sidebar__title">Other</h2>
        <ul className="calendar-sidebar__list">
          <li className="calendar-sidebar__row">
            <button
              type="button"
              className={'calendar-sidebar__check' + (showAlarms ? ' calendar-sidebar__check--on' : '')}
              style={{ ['--calendar-color' as string]: calendarColorHex('amber') }}
              onClick={() => onToggleAlarms(!showAlarms)}
              aria-pressed={showAlarms}
              aria-label={showAlarms ? 'Hide alarms' : 'Show alarms'}
            >
              {showAlarms && <CheckIcon size={11} />}
            </button>
            <span className="calendar-sidebar__name calendar-sidebar__name--static">
              <AlarmIcon size={12} />
              <span className="calendar-sidebar__name-text">Alarms</span>
            </span>
          </li>
        </ul>
        <p className="calendar-sidebar__note">
          Alarms come from the Alarms page and can’t be edited here.
        </p>
      </section>

      <section className="calendar-sidebar__section">
        <h2 className="calendar-sidebar__title">Google Calendar</h2>

        {google?.status === 'connected' ? (
          <div className="calendar-sidebar__google">
            <p className="calendar-sidebar__account">
              <GoogleIcon size={13} />
              <span>{google.account ?? 'Connected'}</span>
            </p>
            <p className="calendar-sidebar__note">
              {syncing ? 'Syncing…' : formatLastSynced(google.lastSyncedAt)}
            </p>
            {googleCalendars.length > 0 && (
              <ul className="calendar-sidebar__list">
                {googleCalendars.map((calendar) => (
                  <CalendarRow
                    key={calendar.id}
                    calendar={calendar}
                    onToggleVisible={(visible) => onToggleVisible(calendar, visible)}
                    onChangeColor={(color) => onChangeColor(calendar, color)}
                    onDelete={null}
                  />
                ))}
              </ul>
            )}
            <div className="calendar-sidebar__google-actions">
              <Button variant="secondary" onClick={onSync} disabled={syncing}>
                <RestartIcon size={13} />
                {syncing ? 'Syncing…' : 'Sync now'}
              </Button>
              <Button variant="ghost" onClick={onDisconnect}>
                Disconnect
              </Button>
            </div>
          </div>
        ) : (
          <div className="calendar-sidebar__google">
            <p className="calendar-sidebar__note">
              Connect an account to see your Google events here and push the ones you create back up. Everything on
              this page keeps working without it.
            </p>

            {google?.configured ? (
              <Button variant="primary" onClick={onConnect} disabled={google.status === 'connecting'}>
                <GoogleIcon size={14} />
                {google.status === 'connecting' ? 'Waiting for Google…' : 'Connect Google Calendar'}
              </Button>
            ) : (
              <p className="calendar-sidebar__note calendar-sidebar__note--warn">
                No Google OAuth client is set up in this build. Add your own client ID below to connect.
              </p>
            )}

            {google?.status === 'error' && google.message && (
              <p className="calendar-sidebar__error">{google.message}</p>
            )}

            <button type="button" className="calendar-sidebar__link" onClick={() => setShowCredentials((prev) => !prev)}>
              {showCredentials ? 'Hide' : google?.configured ? 'Use my own OAuth client' : 'Set up an OAuth client'}
            </button>

            {showCredentials && (
              <div className="calendar-sidebar__credentials">
                <p className="calendar-sidebar__note">
                  In Google Cloud Console, create an OAuth client of type <strong>Desktop app</strong> and enable the
                  Google Calendar API, then paste its ID and secret here. They’re stored encrypted on this machine only.
                </p>
                <input
                  className="calendar-sidebar__input"
                  value={clientId}
                  onChange={(changeEvent) => setClientId(changeEvent.target.value)}
                  placeholder="Client ID"
                  spellCheck={false}
                />
                <input
                  className="calendar-sidebar__input"
                  value={clientSecret}
                  onChange={(changeEvent) => setClientSecret(changeEvent.target.value)}
                  placeholder="Client secret"
                  type="password"
                  spellCheck={false}
                />
                <div className="calendar-sidebar__add-actions">
                  {google?.customCredentials && (
                    <Button variant="ghost" onClick={onClearCredentials}>
                      Remove
                    </Button>
                  )}
                  <Button
                    variant="primary"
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
                <button
                  type="button"
                  className="calendar-sidebar__link"
                  onClick={() => void window.api.system.openExternal(CREDENTIALS_HELP_URL)}
                >
                  Open Google Cloud Console
                </button>
              </div>
            )}
          </div>
        )}
      </section>
    </aside>
  )
}
