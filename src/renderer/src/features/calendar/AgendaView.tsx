import type { JSX } from 'react'
import EmptyState from '../../components/EmptyState'
import { AlarmIcon, RepeatIcon } from '../../components/icons'
import {
  addDays,
  formatDayHeading,
  formatTime,
  isToday,
  itemsOnDay,
  spansWholeDay,
  startOfDay,
  type CalendarItem
} from './calendarGrid'
import './AgendaView.css'

type AgendaViewProps = {
  anchorMs: number
  /** How many days forward to list. */
  days: number
  items: CalendarItem[]
  onSelectItem: (item: CalendarItem) => void
}

export default function AgendaView({ anchorMs, days, items, onSelectItem }: AgendaViewProps): JSX.Element {
  const dayStarts = Array.from({ length: days }, (_, index) => addDays(startOfDay(anchorMs), index))
  // Empty days are skipped entirely — a schedule list is about what's on, not
  // about showing thirty rows of "nothing".
  const populated = dayStarts
    .map((dayStart) => ({ dayStart, dayItems: itemsOnDay(items, dayStart) }))
    .filter((entry) => entry.dayItems.length > 0)

  if (populated.length === 0) {
    return (
      <div className="agenda-view agenda-view--empty">
        <EmptyState
          title="Nothing scheduled"
          description="There are no events or alarms in the next 30 days."
        />
      </div>
    )
  }

  return (
    <div className="agenda-view">
      {populated.map(({ dayStart, dayItems }) => (
        <section key={dayStart} className="agenda-view__day">
          <h3 className={'agenda-view__heading' + (isToday(dayStart) ? ' agenda-view__heading--today' : '')}>
            {formatDayHeading(dayStart)}
          </h3>
          <ul className="agenda-view__list">
            {dayItems.map((item) => (
              <li key={item.key}>
                <button type="button" className="agenda-view__row" onClick={() => onSelectItem(item)}>
                  <span className="agenda-view__time">
                    {spansWholeDay(item, dayStart) ? 'All day' : formatTime(item.startMs)}
                  </span>
                  <span className="agenda-view__bar" style={{ background: item.colorHex }} aria-hidden="true" />
                  <span className="agenda-view__body">
                    <span className="agenda-view__title">
                      {item.source === 'alarm' && <AlarmIcon size={12} />}
                      {item.title}
                      {item.recurring && item.source !== 'alarm' && <RepeatIcon size={11} />}
                    </span>
                    {item.location && <span className="agenda-view__location">{item.location}</span>}
                  </span>
                  {!spansWholeDay(item, dayStart) && item.source !== 'alarm' && (
                    <span className="agenda-view__until">until {formatTime(item.endMs)}</span>
                  )}
                  {item.source === 'alarm' && <span className="agenda-view__tag">Alarm</span>}
                  {item.pendingSync && <span className="agenda-view__tag agenda-view__tag--pending">Not synced</span>}
                </button>
              </li>
            ))}
          </ul>
        </section>
      ))}
    </div>
  )
}
