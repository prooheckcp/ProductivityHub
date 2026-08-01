import { useEffect, useMemo, useState } from 'react'
import type { JSX } from 'react'
import { useNavigate, useParams } from 'react-router-dom'
import type { CalendarCollection, CalendarEvent } from '@shared/types'
import PageHeader from '../components/PageHeader'
import Button from '../components/Button'
import ConfirmDialog from '../components/ConfirmDialog'
import { AlarmIcon, PlusIcon } from '../components/icons'
import { useClockContext } from '../features/clock/ClockContext'
import { useCalendar } from '../features/calendar/useCalendar'
import CalendarSidebar from '../features/calendar/CalendarSidebar'
import MonthView from '../features/calendar/MonthView'
import TimeGridView from '../features/calendar/TimeGridView'
import AgendaView from '../features/calendar/AgendaView'
import EventFormModal from '../features/calendar/EventFormModal'
import { SHOW_ALARMS_KEY } from '../features/calendar/constants'
import {
  CALENDAR_VIEWS,
  atHour,
  buildAlarmItems,
  buildEventItems,
  formatViewTitle,
  stepAnchor,
  viewWindow,
  type CalendarItem,
  type CalendarViewMode
} from '../features/calendar/calendarGrid'
import './Calendar.css'

const VIEW_LABELS: Record<CalendarViewMode, string> = {
  month: 'Month',
  week: 'Week',
  day: 'Day',
  agenda: 'Schedule'
}

const AGENDA_DAYS = 30

/** Default hour for an event created by clicking a month cell, which carries a
 *  day but no time of its own. */
const MONTH_CLICK_HOUR = 9

function isViewMode(value: string | undefined): value is CalendarViewMode {
  return CALENDAR_VIEWS.includes(value as CalendarViewMode)
}

/** A new event's default start when the user hits "New event" rather than
 *  clicking a slot: the next half hour, so it isn't dated in the past. */
function nextHalfHour(): number {
  const slot = 30 * 60_000
  return Math.ceil(Date.now() / slot) * slot
}

export default function Calendar(): JSX.Element {
  const { view: viewParam } = useParams<{ view?: string }>()
  const view: CalendarViewMode = isViewMode(viewParam) ? viewParam : 'month'
  const navigate = useNavigate()

  const [anchorMs, setAnchorMs] = useState(() => Date.now())
  const [showAlarms, setShowAlarms] = useState(() => localStorage.getItem(SHOW_ALARMS_KEY) !== 'false')

  const { startMs: windowStartMs, endMs: windowEndMs } = useMemo(
    () => viewWindow(view, anchorMs),
    [view, anchorMs]
  )

  const calendar = useCalendar(windowStartMs, windowEndMs)
  // Alarms are already loaded (and polled) by the layout-level ClockProvider, so
  // reusing it here avoids a second poll of the same data.
  const { alarms } = useClockContext()

  const [creatingAt, setCreatingAt] = useState<{ startMs: number; allDay: boolean } | null>(null)
  const [editing, setEditing] = useState<CalendarEvent | null>(null)
  const [deleting, setDeleting] = useState<CalendarEvent | null>(null)
  const [deletingCalendar, setDeletingCalendar] = useState<CalendarCollection | null>(null)

  const items = useMemo(() => {
    const eventItems = buildEventItems(calendar.events, calendar.calendars, windowStartMs, windowEndMs)
    if (!showAlarms) return eventItems
    return [...eventItems, ...buildAlarmItems(alarms, windowStartMs, windowEndMs)]
  }, [calendar.events, calendar.calendars, alarms, showAlarms, windowStartMs, windowEndMs])

  useEffect(() => {
    localStorage.setItem(SHOW_ALARMS_KEY, String(showAlarms))
  }, [showAlarms])

  function goToView(next: CalendarViewMode): void {
    navigate(`/calendar/${next}`)
  }

  function handleSelectItem(item: CalendarItem): void {
    // Alarms belong to the Alarms page — clicking one goes there rather than
    // opening an event form that couldn't save anything.
    if (item.source === 'alarm') {
      navigate('/clock/alarms')
      return
    }
    const event = calendar.events.find((entry) => entry.id === item.eventId)
    if (!event) return
    if (item.readOnly) return
    setEditing(event)
  }

  function handleCreateAt(startMs: number, allDay: boolean): void {
    if (calendar.writableCalendars.length === 0) return
    setCreatingAt({ startMs, allDay })
  }

  const canCreate = calendar.writableCalendars.length > 0

  return (
    <div className="calendar-page">
      <PageHeader
        title="Calendar"
        subtitle="Your events, alarms and Google Calendar in one place."
        actions={
          <Button variant="primary" onClick={() => handleCreateAt(nextHalfHour(), false)} disabled={!canCreate}>
            <PlusIcon size={15} />
            New Event
          </Button>
        }
      />

      <div className="calendar-page__toolbar">
        <div className="calendar-page__nav">
          <button
            type="button"
            className="calendar-page__step"
            onClick={() => setAnchorMs((prev) => stepAnchor(view, prev, -1))}
            aria-label="Previous"
          >
            ‹
          </button>
          <button type="button" className="calendar-page__today" onClick={() => setAnchorMs(Date.now())}>
            Today
          </button>
          <button
            type="button"
            className="calendar-page__step"
            onClick={() => setAnchorMs((prev) => stepAnchor(view, prev, 1))}
            aria-label="Next"
          >
            ›
          </button>
          <h2 className="calendar-page__title">{formatViewTitle(view, anchorMs)}</h2>
        </div>

        <div className="calendar-page__views">
          {CALENDAR_VIEWS.map((mode) => (
            <button
              key={mode}
              type="button"
              className={'calendar-page__view' + (view === mode ? ' calendar-page__view--active' : '')}
              onClick={() => goToView(mode)}
            >
              {VIEW_LABELS[mode]}
            </button>
          ))}
        </div>
      </div>

      {calendar.error && (
        <div className="calendar-page__banner">
          <span>{calendar.error}</span>
          <button type="button" onClick={calendar.dismissError} aria-label="Dismiss">
            ×
          </button>
        </div>
      )}

      <div className="calendar-page__body">
        {view === 'month' && (
          <MonthView
            anchorMs={anchorMs}
            items={items}
            onSelectItem={handleSelectItem}
            onCreateAt={(dayStartMs) => handleCreateAt(atHour(dayStartMs, MONTH_CLICK_HOUR), false)}
            onOpenDay={(dayStartMs) => {
              setAnchorMs(dayStartMs)
              goToView('day')
            }}
          />
        )}

        {(view === 'week' || view === 'day') && (
          <TimeGridView
            view={view}
            anchorMs={anchorMs}
            items={items}
            onSelectItem={handleSelectItem}
            onCreateAt={handleCreateAt}
          />
        )}

        {view === 'agenda' && (
          <AgendaView anchorMs={anchorMs} days={AGENDA_DAYS} items={items} onSelectItem={handleSelectItem} />
        )}

        <CalendarSidebar
          calendars={calendar.calendars}
          google={calendar.google}
          showAlarms={showAlarms}
          onToggleAlarms={setShowAlarms}
          onToggleVisible={(target, visible) => void calendar.updateCalendar(target.id, { visible })}
          onChangeColor={(target, color) => void calendar.updateCalendar(target.id, { color })}
          onCreateCalendar={(name, color) => void calendar.createCalendar(name, color)}
          onDeleteCalendar={setDeletingCalendar}
          onConnect={() => void calendar.connectGoogle()}
          onDisconnect={() => void calendar.disconnectGoogle()}
          onSync={() => void calendar.syncNow()}
          onSetCredentials={(clientId, clientSecret) => void calendar.setCredentials(clientId, clientSecret)}
          onClearCredentials={() => void calendar.clearCredentials()}
        />
      </div>

      {!canCreate && !calendar.loading && (
        <p className="calendar-page__hint">
          <AlarmIcon size={13} />
          Every calendar is view-only right now — add one in the sidebar to start creating events.
        </p>
      )}

      {creatingAt && (
        <EventFormModal
          event={null}
          initialStartMs={creatingAt.startMs}
          initialAllDay={creatingAt.allDay}
          calendars={calendar.writableCalendars}
          onClose={() => setCreatingAt(null)}
          onSubmit={calendar.createEvent}
        />
      )}

      {editing && (
        <EventFormModal
          event={editing}
          initialStartMs={editing.startMs}
          initialAllDay={editing.allDay}
          calendars={calendar.writableCalendars}
          onClose={() => setEditing(null)}
          onSubmit={(input) => calendar.updateEvent(editing.id, input)}
          onDelete={() => {
            setDeleting(editing)
            setEditing(null)
          }}
        />
      )}

      {deleting && (
        <ConfirmDialog
          title="Delete this event?"
          description={
            deleting.googleEventId
              ? 'It will also be removed from your Google Calendar.'
              : "This can't be undone."
          }
          confirmLabel="Delete"
          onConfirm={async () => {
            await calendar.removeEvent(deleting.id)
            setDeleting(null)
          }}
          onCancel={() => setDeleting(null)}
        />
      )}

      {deletingCalendar && (
        <ConfirmDialog
          title={`Delete "${deletingCalendar.name}"?`}
          description="Every event on this calendar will be deleted too. This can't be undone."
          confirmLabel="Delete"
          onConfirm={async () => {
            await calendar.removeCalendar(deletingCalendar.id)
            setDeletingCalendar(null)
          }}
          onCancel={() => setDeletingCalendar(null)}
        />
      )}
    </div>
  )
}
