import { useCallback, useEffect, useRef, useState } from 'react'
import type { PointerEvent as ReactPointerEvent } from 'react'
import { DAY_MS, addDays, startOfDay, type CalendarItem } from './calendarGrid'

// Drag-to-reschedule, shared by the month grid and the day/week time grid.
//
// Built on pointer events rather than HTML5 drag-and-drop: native DnD gives no
// control over the drag image, fires no useful move events over the drop target,
// and can't express "snap to the nearest 15 minutes". Everything here is a
// pointer capture plus arithmetic.
//
// Both grids mark their drop zones with `data-day-start` (local midnight, ms),
// so the hook resolves the target by hit-testing the pointer rather than each
// view having to register itself.

/** Pixels the pointer must travel before a press becomes a drag. Without this,
 *  the tiny movement in an ordinary click would reschedule the event instead of
 *  opening it. */
const DRAG_THRESHOLD_PX = 4

/** How long clicks are swallowed after a drag ends. The browser fires a click on
 *  pointerup even when the pointer travelled, which would otherwise open the
 *  edit dialog for the event just dropped, or create a new one on the cell under it. */
const CLICK_SUPPRESSION_MS = 300

const SNAP_MINUTES = 15

export type DragMode = 'day' | 'time'

export type DragPreview = {
  key: string
  startMs: number
  endMs: number
}

type DragOrigin = {
  item: CalendarItem
  pointerX: number
  pointerY: number
  /** Offset between the pointer and the item's start, so the block keeps its
   *  grab point instead of snapping its top edge to the cursor. */
  grabOffsetMs: number
  durationMs: number
}

function dayStartUnderPointer(clientX: number, clientY: number): { dayStartMs: number; rect: DOMRect } | null {
  const element = document.elementFromPoint(clientX, clientY)
  const zone = element?.closest('[data-day-start]')
  if (!(zone instanceof HTMLElement)) return null
  const dayStartMs = Number(zone.dataset.dayStart)
  if (!Number.isFinite(dayStartMs)) return null
  return { dayStartMs, rect: zone.getBoundingClientRect() }
}

function snap(ms: number): number {
  const step = SNAP_MINUTES * 60_000
  return Math.round(ms / step) * step
}

export function useEventDrag(
  mode: DragMode,
  onCommit: (item: CalendarItem, startMs: number, endMs: number) => void
) {
  const [preview, setPreview] = useState<DragPreview | null>(null)
  const origin = useRef<DragOrigin | null>(null)
  const active = useRef(false)
  const suppressClicksUntil = useRef(0)
  // Read inside window listeners, which are bound once and would otherwise close
  // over a stale `mode`/`onCommit` from the render that attached them.
  const latest = useRef({ mode, onCommit })
  latest.current = { mode, onCommit }

  const finish = useCallback(() => {
    origin.current = null
    active.current = false
    setPreview(null)
  }, [])

  useEffect(() => {
    function handleMove(pointerEvent: PointerEvent): void {
      const start = origin.current
      if (!start) return

      const travelled = Math.hypot(pointerEvent.clientX - start.pointerX, pointerEvent.clientY - start.pointerY)
      if (!active.current) {
        if (travelled < DRAG_THRESHOLD_PX) return
        active.current = true
        // Suppresses text selection and the I-beam cursor for the whole drag.
        document.body.classList.add('calendar-dragging')
      }

      const target = dayStartUnderPointer(pointerEvent.clientX, pointerEvent.clientY)
      if (!target) return

      let startMs: number
      if (latest.current.mode === 'time') {
        const ratio = Math.min(Math.max((pointerEvent.clientY - target.rect.top) / target.rect.height, 0), 1)
        startMs = snap(target.dayStartMs + ratio * DAY_MS + start.grabOffsetMs)
      } else {
        // Month cells carry no time, so only the date changes — the event keeps
        // the time of day it already had.
        const dayShift = Math.round((target.dayStartMs - startOfDay(start.item.startMs)) / DAY_MS)
        startMs = addDays(start.item.startMs, dayShift)
      }

      setPreview({ key: start.item.key, startMs, endMs: startMs + start.durationMs })
    }

    function handleUp(): void {
      const start = origin.current
      const wasActive = active.current
      document.body.classList.remove('calendar-dragging')

      if (start && wasActive) {
        suppressClicksUntil.current = Date.now() + CLICK_SUPPRESSION_MS
        setPreview((current) => {
          // Only commit a real move; dropping an event back where it started
          // shouldn't mark it dirty or (for Google events) trigger a push.
          if (current && current.startMs !== start.item.startMs) {
            latest.current.onCommit(start.item, current.startMs, current.endMs)
          }
          return null
        })
      }
      finish()
    }

    function handleKey(keyEvent: KeyboardEvent): void {
      if (keyEvent.key !== 'Escape' || !origin.current) return
      document.body.classList.remove('calendar-dragging')
      finish()
    }

    window.addEventListener('pointermove', handleMove)
    window.addEventListener('pointerup', handleUp)
    window.addEventListener('keydown', handleKey)
    return () => {
      window.removeEventListener('pointermove', handleMove)
      window.removeEventListener('pointerup', handleUp)
      window.removeEventListener('keydown', handleKey)
    }
  }, [finish])

  const onPointerDown = useCallback((pointerEvent: ReactPointerEvent, item: CalendarItem): void => {
    // Left button only, and never for things this page doesn't own: alarms, task
    // deadlines, and events on read-only Google calendars.
    if (pointerEvent.button !== 0 || item.readOnly || item.eventId === null) return

    origin.current = {
      item,
      pointerX: pointerEvent.clientX,
      pointerY: pointerEvent.clientY,
      grabOffsetMs: 0,
      durationMs: Math.max(0, item.endMs - item.startMs)
    }

    if (mode === 'time') {
      const target = dayStartUnderPointer(pointerEvent.clientX, pointerEvent.clientY)
      if (target) {
        const ratio = Math.min(Math.max((pointerEvent.clientY - target.rect.top) / target.rect.height, 0), 1)
        origin.current.grabOffsetMs = item.startMs - (target.dayStartMs + ratio * DAY_MS)
      }
    }
  }, [mode])

  /** True while a click should be ignored because it's the tail of a drag. */
  const shouldSuppressClick = useCallback(() => Date.now() < suppressClicksUntil.current, [])

  return { preview, onPointerDown, shouldSuppressClick, dragging: preview !== null }
}

/** Swap the dragged item's times for its live preview, so every view reflows
 *  through its normal layout path instead of needing drag-aware rendering. */
export function applyDragPreview(items: CalendarItem[], preview: DragPreview | null): CalendarItem[] {
  if (!preview) return items
  return items.map((item) =>
    item.key === preview.key ? { ...item, startMs: preview.startMs, endMs: preview.endMs, dragging: true } : item
  )
}
