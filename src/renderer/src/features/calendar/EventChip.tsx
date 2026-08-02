import type { JSX, PointerEvent } from 'react'
import { AlarmIcon, ChecklistIcon, RepeatIcon } from '../../components/icons'
import { formatTimeCompact, type CalendarItem } from './calendarGrid'
import './EventChip.css'

type EventChipProps = {
  item: CalendarItem
  /** Month/agenda chips show a dot plus a time; grid blocks fill their slot. */
  variant?: 'chip' | 'block'
  onClick: () => void
  /** Starts a drag-to-reschedule. Omitted where dragging makes no sense (agenda). */
  onPointerDown?: (pointerEvent: PointerEvent) => void
}

/**
 * One event (or alarm ring) as a clickable chip.
 *
 * Colour arrives as a hex string rather than a class because a calendar's colour
 * is user data — it can't be a fixed stylesheet rule. It's fed in as a custom
 * property so the CSS can derive both the solid dot and the translucent fill.
 */
export default function EventChip({ item, variant = 'chip', onClick, onPointerDown }: EventChipProps): JSX.Element {
  const isAlarm = item.source === 'alarm'
  const isTask = item.source === 'task'
  const timeLabel = item.allDay ? null : formatTimeCompact(item.startMs)
  const draggable = onPointerDown !== undefined && !item.readOnly && item.eventId !== null

  return (
    <button
      type="button"
      className={
        `event-chip event-chip--${variant}` +
        (isAlarm ? ' event-chip--alarm' : '') +
        (isTask ? ' event-chip--task' : '') +
        (item.done ? ' event-chip--done' : '') +
        (draggable ? ' event-chip--draggable' : '') +
        (item.dragging ? ' event-chip--dragging' : '')
      }
      style={{ ['--event-color' as string]: item.colorHex }}
      onPointerDown={draggable ? onPointerDown : undefined}
      onClick={(clickEvent) => {
        // Cells behind the chip open the create form; without this a chip click
        // would also start a new event on that day.
        clickEvent.stopPropagation()
        onClick()
      }}
      title={
        (item.location ? `${item.title} — ${item.location}` : item.title) +
        (isAlarm ? ' (alarm)' : '') +
        (isTask ? ` (task deadline${item.done ? ', done' : ''})` : '') +
        (item.pendingSync ? ' · not yet synced' : '')
      }
    >
      {variant === 'chip' && <span className="event-chip__dot" aria-hidden="true" />}
      {isAlarm && <AlarmIcon size={11} />}
      {isTask && <ChecklistIcon size={11} />}
      <span className="event-chip__title">{item.title}</span>
      {item.recurring && !isAlarm && (
        <span className="event-chip__badge" aria-label="Repeats">
          <RepeatIcon size={10} />
        </span>
      )}
      {item.pendingSync && (
        <span className="event-chip__pending" title="Waiting to sync to Google" aria-label="Waiting to sync">
          ↑
        </span>
      )}
      {timeLabel && <span className="event-chip__time">{timeLabel}</span>}
    </button>
  )
}
