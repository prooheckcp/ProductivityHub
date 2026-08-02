import { useEffect, useRef } from 'react'
import type { JSX, MouseEvent, PointerEvent as ReactPointerEvent } from 'react'
import EventChip from './EventChip'
import {
  DAY_MS,
  addDays,
  allDayItems,
  isToday,
  itemsOnDay,
  layoutDayItems,
  snapToSlot,
  startOfDay,
  startOfWeek,
  type CalendarItem
} from './calendarGrid'
import './TimeGridView.css'

type TimeGridViewProps = {
  view: 'week' | 'day'
  anchorMs: number
  items: CalendarItem[]
  onSelectItem: (item: CalendarItem) => void
  /** Clicked slot's start time, plus whether it came from the all-day strip. */
  onCreateAt: (startMs: number, allDay: boolean) => void
  onItemPointerDown: (pointerEvent: ReactPointerEvent, item: CalendarItem) => void
}

const HOURS = Array.from({ length: 24 }, (_, hour) => hour)

// Where the scroll area lands on mount. Opening on midnight would show an empty
// grid for most people; 7am puts the working day in view immediately.
const INITIAL_SCROLL_HOUR = 7

function hourLabel(hour: number): string {
  if (hour === 0) return ''
  const date = new Date()
  date.setHours(hour, 0, 0, 0)
  return date.toLocaleTimeString(undefined, { hour: 'numeric' })
}

export default function TimeGridView({
  view,
  anchorMs,
  items,
  onSelectItem,
  onCreateAt,
  onItemPointerDown
}: TimeGridViewProps): JSX.Element {
  const scrollRef = useRef<HTMLDivElement>(null)
  const days =
    view === 'day'
      ? [startOfDay(anchorMs)]
      : Array.from({ length: 7 }, (_, index) => addDays(startOfWeek(anchorMs), index))

  useEffect(() => {
    const container = scrollRef.current
    if (!container) return
    container.scrollTop = (container.scrollHeight * INITIAL_SCROLL_HOUR) / 24
    // Only on mount / view switch: re-running on every navigation would yank the
    // scroll position back while the user is reading a later part of the day.
  }, [view])

  const now = Date.now()
  const nowPct = ((now - startOfDay(now)) / DAY_MS) * 100
  const hasAllDay = days.some((dayStart) => allDayItems(itemsOnDay(items, dayStart), dayStart).length > 0)

  function handleColumnClick(clickEvent: MouseEvent<HTMLDivElement>, dayStart: number): void {
    const bounds = clickEvent.currentTarget.getBoundingClientRect()
    const ratio = Math.min(Math.max((clickEvent.clientY - bounds.top) / bounds.height, 0), 1)
    onCreateAt(snapToSlot(dayStart + ratio * DAY_MS), false)
  }

  return (
    <div className={`time-grid time-grid--${view}`}>
      <div className="time-grid__header">
        <div className="time-grid__gutter-head" />
        {days.map((dayStart) => {
          const date = new Date(dayStart)
          return (
            <div
              key={dayStart}
              className={'time-grid__day-head' + (isToday(dayStart) ? ' time-grid__day-head--today' : '')}
            >
              <span className="time-grid__day-name">
                {date.toLocaleDateString(undefined, { weekday: 'short' })}
              </span>
              <span className="time-grid__day-num">{date.getDate()}</span>
            </div>
          )
        })}
      </div>

      {hasAllDay && (
        <div className="time-grid__allday">
          <div className="time-grid__gutter-label">All day</div>
          {days.map((dayStart) => (
            <div
              key={dayStart}
              data-day-start={dayStart}
              className="time-grid__allday-cell"
              onClick={() => onCreateAt(dayStart, true)}
            >
              {allDayItems(itemsOnDay(items, dayStart), dayStart).map((item) => (
                <EventChip
                  key={item.key}
                  item={item}
                  onClick={() => onSelectItem(item)}
                  onPointerDown={(pointerEvent) => onItemPointerDown(pointerEvent, item)}
                />
              ))}
            </div>
          ))}
        </div>
      )}

      <div className="time-grid__scroll" ref={scrollRef}>
        <div className="time-grid__body">
          <div className="time-grid__gutter">
            {HOURS.map((hour) => (
              <div key={hour} className="time-grid__hour-label">
                <span>{hourLabel(hour)}</span>
              </div>
            ))}
          </div>

          {days.map((dayStart) => (
            <div
              key={dayStart}
              // The hour area is the drop zone: useEventDrag reads this plus the
              // element's rect to turn a pointer position into a time of day.
              data-day-start={dayStart}
              className="time-grid__column"
              onClick={(clickEvent) => handleColumnClick(clickEvent, dayStart)}
            >
              {HOURS.map((hour) => (
                <div key={hour} className="time-grid__slot" />
              ))}

              {isToday(dayStart) && (
                <div className="time-grid__now" style={{ top: `${nowPct}%` }} aria-hidden="true">
                  <span className="time-grid__now-dot" />
                </div>
              )}

              {layoutDayItems(itemsOnDay(items, dayStart), dayStart).map((positioned) => (
                <div
                  key={positioned.item.key}
                  className="time-grid__block"
                  style={{
                    top: `${positioned.topPct}%`,
                    height: `${positioned.heightPct}%`,
                    // Overlapping events split the column between them, with a
                    // small inset so their edges stay distinguishable.
                    left: `calc(${(positioned.column / positioned.columns) * 100}% + 2px)`,
                    width: `calc(${100 / positioned.columns}% - 4px)`
                  }}
                >
                  <EventChip
                    item={positioned.item}
                    variant="block"
                    onClick={() => onSelectItem(positioned.item)}
                    onPointerDown={(pointerEvent) => onItemPointerDown(pointerEvent, positioned.item)}
                  />
                </div>
              ))}
            </div>
          ))}
        </div>
      </div>
    </div>
  )
}
