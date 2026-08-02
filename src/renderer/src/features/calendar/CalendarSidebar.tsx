import { useState } from 'react'
import type { JSX } from 'react'
import type { CalendarCollection } from '@shared/types'
import { CALENDAR_COLORS, CALENDAR_COLOR_KEYS, DEFAULT_CALENDAR_COLOR, calendarColorHex } from '@shared/calendarColors'
import Button from '../../components/Button'
import { AlarmIcon, CheckIcon, ChecklistIcon, PlusIcon, TrashIcon } from '../../components/icons'
import { LOCAL_DEFAULT_CALENDAR_ID } from './constants'
import './CalendarSidebar.css'

// Only what shows on the grid lives here. Connecting/disconnecting Google is a
// setup task, not a per-view toggle, so it sits behind the header button instead
// — buried at the bottom of this list it was easy to miss entirely.
type CalendarSidebarProps = {
  calendars: CalendarCollection[]
  showAlarms: boolean
  onToggleAlarms: (show: boolean) => void
  showTasks: boolean
  onToggleTasks: (show: boolean) => void
  onToggleVisible: (calendar: CalendarCollection, visible: boolean) => void
  onChangeColor: (calendar: CalendarCollection, color: string) => void
  onCreateCalendar: (name: string, color: string) => void
  onDeleteCalendar: (calendar: CalendarCollection) => void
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
  showAlarms,
  onToggleAlarms,
  showTasks,
  onToggleTasks,
  onToggleVisible,
  onChangeColor,
  onCreateCalendar,
  onDeleteCalendar
}: CalendarSidebarProps): JSX.Element {
  const [adding, setAdding] = useState(false)
  const [newName, setNewName] = useState('')
  const [newColor, setNewColor] = useState<string>(DEFAULT_CALENDAR_COLOR)

  const localCalendars = calendars.filter((calendar) => calendar.source === 'local')
  const googleCalendars = calendars.filter((calendar) => calendar.source === 'google')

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

      {googleCalendars.length > 0 && (
        <section className="calendar-sidebar__section">
          <h2 className="calendar-sidebar__title">Google</h2>
          <ul className="calendar-sidebar__list">
            {googleCalendars.map((calendar) => (
              <CalendarRow
                key={calendar.id}
                calendar={calendar}
                onToggleVisible={(visible) => onToggleVisible(calendar, visible)}
                onChangeColor={(color) => onChangeColor(calendar, color)}
                // Google owns these — unsubscribe in Google, or disconnect the
                // account from the header button.
                onDelete={null}
              />
            ))}
          </ul>
        </section>
      )}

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
          <li className="calendar-sidebar__row">
            <button
              type="button"
              className={'calendar-sidebar__check' + (showTasks ? ' calendar-sidebar__check--on' : '')}
              style={{ ['--calendar-color' as string]: calendarColorHex('violet') }}
              onClick={() => onToggleTasks(!showTasks)}
              aria-pressed={showTasks}
              aria-label={showTasks ? 'Hide task deadlines' : 'Show task deadlines'}
            >
              {showTasks && <CheckIcon size={11} />}
            </button>
            <span className="calendar-sidebar__name calendar-sidebar__name--static">
              <ChecklistIcon size={12} />
              <span className="calendar-sidebar__name-text">Task deadlines</span>
            </span>
          </li>
        </ul>
        <p className="calendar-sidebar__note">
          Alarms and task deadlines are shown here but edited on their own pages. Deadlines are coloured by priority.
        </p>
      </section>

    </aside>
  )
}
