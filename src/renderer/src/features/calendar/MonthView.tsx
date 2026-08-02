import { useState } from 'react'
import type { JSX, PointerEvent } from 'react'
import EventChip from './EventChip'
import {
  MONTH_GRID_WEEKS,
  WEEKDAY_LABELS,
  addDays,
  isToday,
  itemsOnDay,
  monthGridStart,
  type CalendarItem
} from './calendarGrid'
import './MonthView.css'

type MonthViewProps = {
  anchorMs: number
  items: CalendarItem[]
  onSelectItem: (item: CalendarItem) => void
  onCreateAt: (dayStartMs: number) => void
  onOpenDay: (dayStartMs: number) => void
  onItemPointerDown: (pointerEvent: PointerEvent, item: CalendarItem) => void
}

// Chips per cell before collapsing into "+N more". Six rows have to fit the
// viewport without scrolling, so the cap is what keeps a busy day from pushing
// the grid taller than the page.
const MAX_CHIPS = 3

export default function MonthView({
  anchorMs,
  items,
  onSelectItem,
  onCreateAt,
  onOpenDay,
  onItemPointerDown
}: MonthViewProps): JSX.Element {
  // Which cells the user chose to un-collapse, keyed by day timestamp.
  const [expanded, setExpanded] = useState<Record<number, boolean>>({})
  const gridStart = monthGridStart(anchorMs)
  const anchorMonth = new Date(anchorMs).getMonth()

  return (
    <div className="month-view">
      <div className="month-view__weekdays">
        {WEEKDAY_LABELS.map((label) => (
          <div key={label} className="month-view__weekday">
            {label}
          </div>
        ))}
      </div>

      <div className="month-view__grid">
        {Array.from({ length: MONTH_GRID_WEEKS * 7 }, (_, index) => {
          const dayStart = addDays(gridStart, index)
          const date = new Date(dayStart)
          const dayItems = itemsOnDay(items, dayStart)
          const isExpanded = expanded[dayStart] === true
          const visible = isExpanded ? dayItems : dayItems.slice(0, MAX_CHIPS)
          const hidden = dayItems.length - visible.length

          return (
            <div
              key={dayStart}
              // Read by useEventDrag's hit test to resolve the drop target.
              data-day-start={dayStart}
              className={
                'month-view__cell' +
                // Leading/trailing days of adjacent months are dimmed, so the
                // month being viewed still reads as a distinct block.
                (date.getMonth() === anchorMonth ? '' : ' month-view__cell--outside') +
                (isToday(dayStart) ? ' month-view__cell--today' : '')
              }
              onClick={() => onCreateAt(dayStart)}
              role="gridcell"
              tabIndex={-1}
            >
              <button
                type="button"
                className="month-view__daynum"
                onClick={(clickEvent) => {
                  clickEvent.stopPropagation()
                  onOpenDay(dayStart)
                }}
                title="Open this day"
              >
                {date.getDate()}
              </button>

              <div className="month-view__items">
                {visible.map((item) => (
                  <EventChip
                    key={item.key}
                    item={item}
                    onClick={() => onSelectItem(item)}
                    onPointerDown={(pointerEvent) => onItemPointerDown(pointerEvent, item)}
                  />
                ))}
                {hidden > 0 && (
                  <button
                    type="button"
                    className="month-view__more"
                    onClick={(clickEvent) => {
                      clickEvent.stopPropagation()
                      setExpanded((prev) => ({ ...prev, [dayStart]: true }))
                    }}
                  >
                    +{hidden} more
                  </button>
                )}
              </div>
            </div>
          )
        })}
      </div>
    </div>
  )
}
