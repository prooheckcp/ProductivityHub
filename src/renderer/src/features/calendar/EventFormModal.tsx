import { useMemo, useState } from 'react'
import type { JSX } from 'react'
import type {
  CalendarCollection,
  CalendarEvent,
  CalendarEventFormInput,
  CalendarRecurrence,
  CalendarRecurrenceFreq,
  Task
} from '@shared/types'
import { CALENDAR_COLORS, CALENDAR_COLOR_KEYS, calendarColorHex } from '@shared/calendarColors'
import { emptyCalendarRecurrence } from '@shared/calendarRecurrence'
import Modal from '../../components/Modal'
import Button from '../../components/Button'
import { CheckIcon } from '../../components/icons'
import { WEEKDAY_LABELS, addDays, startOfDay } from './calendarGrid'
import './EventFormModal.css'

type EventFormModalProps = {
  /** Editing when set, creating otherwise. */
  event: CalendarEvent | null
  /** Prefill for a new event (the slot or day the user clicked). */
  initialStartMs: number
  initialAllDay: boolean
  calendars: CalendarCollection[]
  /** Every task, for the "linked tasks" picker. */
  tasks: Task[]
  /** Opens a linked task in the To-Do page. */
  onOpenTask: (taskId: string) => void
  onClose: () => void
  onSubmit: (input: CalendarEventFormInput) => Promise<unknown>
  onDelete?: () => void
}

const DEFAULT_DURATION_MS = 60 * 60 * 1000

const REMINDER_PRESETS = [
  { minutes: 0, label: 'At start' },
  { minutes: 5, label: '5 min' },
  { minutes: 10, label: '10 min' },
  { minutes: 30, label: '30 min' },
  { minutes: 60, label: '1 hour' },
  { minutes: 1440, label: '1 day' }
]

const FREQ_OPTIONS: { value: CalendarRecurrenceFreq | 'none'; label: string }[] = [
  { value: 'none', label: 'Does not repeat' },
  { value: 'daily', label: 'Daily' },
  { value: 'weekly', label: 'Weekly' },
  { value: 'monthly', label: 'Monthly' },
  { value: 'yearly', label: 'Yearly' }
]

type RecurrenceEnd = 'never' | 'count' | 'until'

// ---- <input type="date"|"time"> conversion. Both are local-time strings, so
// everything here goes through local Date parts rather than toISOString(), which
// would shift the date for anyone not on UTC. ----

function toDateInput(ms: number): string {
  const date = new Date(ms)
  return `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, '0')}-${String(date.getDate()).padStart(2, '0')}`
}

function toTimeInput(ms: number): string {
  const date = new Date(ms)
  return `${String(date.getHours()).padStart(2, '0')}:${String(date.getMinutes()).padStart(2, '0')}`
}

function fromInputs(dateValue: string, timeValue: string): number {
  const [year, month, day] = dateValue.split('-').map(Number)
  const [hour, minute] = (timeValue || '00:00').split(':').map(Number)
  return new Date(year, (month || 1) - 1, day || 1, hour || 0, minute || 0, 0, 0).getTime()
}

export default function EventFormModal({
  event,
  initialStartMs,
  initialAllDay,
  calendars,
  tasks,
  onOpenTask,
  onClose,
  onSubmit,
  onDelete
}: EventFormModalProps): JSX.Element {
  const startMs = event?.startMs ?? initialStartMs
  const endMs = event?.endMs ?? initialStartMs + DEFAULT_DURATION_MS
  const allDayInitial = event?.allDay ?? initialAllDay

  const [title, setTitle] = useState(event?.title ?? '')
  const [calendarId, setCalendarId] = useState(event?.calendarId ?? calendars[0]?.id ?? '')
  const [allDay, setAllDay] = useState(allDayInitial)
  const [startDate, setStartDate] = useState(() => toDateInput(startMs))
  const [startTime, setStartTime] = useState(() => toTimeInput(startMs))
  // All-day ranges are stored with an exclusive end but shown inclusively — the
  // user picked "through Friday", not "up to Saturday morning".
  const [endDate, setEndDate] = useState(() => toDateInput(allDayInitial ? addDays(endMs, -1) : endMs))
  const [endTime, setEndTime] = useState(() => toTimeInput(endMs))
  const [location, setLocation] = useState(event?.location ?? '')
  const [description, setDescription] = useState(event?.description ?? '')
  const [color, setColor] = useState<string | null>(event?.color ?? null)
  const [reminders, setReminders] = useState<number[]>(event?.reminderMinutes ?? [])
  const [taskIds, setTaskIds] = useState<string[]>(event?.taskIds ?? [])
  const [taskQuery, setTaskQuery] = useState('')

  const [recurrence, setRecurrence] = useState<CalendarRecurrence | null>(event?.recurrence ?? null)
  const [recurrenceEnd, setRecurrenceEnd] = useState<RecurrenceEnd>(() => {
    if (!event?.recurrence) return 'never'
    if (event.recurrence.count > 0) return 'count'
    return event.recurrence.untilMs !== null ? 'until' : 'never'
  })

  const [submitting, setSubmitting] = useState(false)
  const [validationError, setValidationError] = useState<string | null>(null)

  const selectedCalendar = calendars.find((calendar) => calendar.id === calendarId)
  const effectiveColorHex = calendarColorHex(color ?? selectedCalendar?.color)

  // A Google event that already exists upstream can't change calendars: moving
  // between calendars is a different API operation (move, not patch) and doing
  // it as a patch would silently strand the original.
  const calendarLocked = event !== null && event.googleEventId !== null

  const recurrenceSummaryDays = useMemo(() => recurrence?.daysOfWeek ?? [], [recurrence])

  const linkedTasks = useMemo(
    // Preserve the stored order, and skip ids whose task has since been deleted
    // rather than carrying a tombstone around.
    () => taskIds.map((id) => tasks.find((task) => task.id === id)).filter((task): task is Task => task !== undefined),
    [taskIds, tasks]
  )

  const taskMatches = useMemo(() => {
    const query = taskQuery.trim().toLowerCase()
    if (query === '') return []
    return tasks
      .filter((task) => !taskIds.includes(task.id) && task.name.toLowerCase().includes(query))
      .slice(0, 6)
  }, [taskQuery, tasks, taskIds])

  function patchRecurrence(patch: Partial<CalendarRecurrence>): void {
    setRecurrence((prev) => ({ ...(prev ?? emptyCalendarRecurrence()), ...patch }))
  }

  function handleFreqChange(value: CalendarRecurrenceFreq | 'none'): void {
    if (value === 'none') {
      setRecurrence(null)
      setRecurrenceEnd('never')
      return
    }
    setRecurrence((prev) => ({ ...(prev ?? emptyCalendarRecurrence(value)), freq: value }))
  }

  function toggleReminder(minutes: number): void {
    setReminders((prev) => (prev.includes(minutes) ? prev.filter((entry) => entry !== minutes) : [...prev, minutes]))
  }

  function toggleWeekday(day: number): void {
    const days = recurrenceSummaryDays.includes(day)
      ? recurrenceSummaryDays.filter((entry) => entry !== day)
      : [...recurrenceSummaryDays, day]
    patchRecurrence({ daysOfWeek: days })
  }

  function buildInput(): CalendarEventFormInput | string {
    if (!calendarId) return 'Pick a calendar for this event.'

    const resolvedStart = allDay ? startOfDay(fromInputs(startDate, '00:00')) : fromInputs(startDate, startTime)
    // Inclusive end date in the form, exclusive midnight in storage.
    const resolvedEnd = allDay
      ? addDays(startOfDay(fromInputs(endDate, '00:00')), 1)
      : fromInputs(endDate, endTime)

    if (Number.isNaN(resolvedStart) || Number.isNaN(resolvedEnd)) return 'Enter a valid date and time.'
    if (resolvedEnd <= resolvedStart) return 'The end must come after the start.'

    let resolvedRecurrence: CalendarRecurrence | null = null
    if (recurrence) {
      resolvedRecurrence = {
        ...recurrence,
        interval: Math.max(1, recurrence.interval || 1),
        count: recurrenceEnd === 'count' ? Math.max(1, recurrence.count || 1) : 0,
        untilMs: recurrenceEnd === 'until' ? recurrence.untilMs : null
      }
      if (recurrenceEnd === 'until' && resolvedRecurrence.untilMs === null) {
        return 'Pick the date the repeat should end on.'
      }
    }

    return {
      calendarId,
      title,
      description,
      location,
      allDay,
      startMs: resolvedStart,
      endMs: resolvedEnd,
      recurrence: resolvedRecurrence,
      reminderMinutes: reminders,
      color,
      taskIds
    }
  }

  async function handleSubmit(): Promise<void> {
    const input = buildInput()
    if (typeof input === 'string') {
      setValidationError(input)
      return
    }
    setValidationError(null)
    setSubmitting(true)
    try {
      await onSubmit(input)
      onClose()
    } catch (error) {
      setValidationError(error instanceof Error ? error.message : String(error))
      setSubmitting(false)
    }
  }

  return (
    <Modal
      title={event ? 'Edit event' : 'New event'}
      width={540}
      onClose={onClose}
      footer={
        <div className="event-form__footer">
          {onDelete && (
            <Button variant="danger" onClick={onDelete} disabled={submitting}>
              Delete
            </Button>
          )}
          <div className="event-form__footer-right">
            <Button variant="ghost" onClick={onClose} disabled={submitting}>
              Cancel
            </Button>
            <Button variant="primary" onClick={handleSubmit} disabled={submitting}>
              {submitting ? 'Saving…' : 'Save'}
            </Button>
          </div>
        </div>
      }
    >
      <div className="form-fields event-form">
        <label className="form-field">
          Title
          <input
            value={title}
            onChange={(changeEvent) => setTitle(changeEvent.target.value)}
            placeholder="Add a title"
            autoFocus
          />
        </label>

        <div className="event-form__row">
          <label className="form-field event-form__grow">
            Calendar
            <select
              className="event-form__select"
              value={calendarId}
              disabled={calendarLocked}
              onChange={(changeEvent) => setCalendarId(changeEvent.target.value)}
            >
              {calendars.map((calendar) => (
                <option key={calendar.id} value={calendar.id}>
                  {calendar.name}
                  {calendar.source === 'google' ? ' (Google)' : ''}
                </option>
              ))}
            </select>
          </label>

          <label className="form-field">
            Colour
            <div className="event-form__colors">
              <button
                type="button"
                className={'event-form__color' + (color === null ? ' event-form__color--active' : '')}
                style={{ background: calendarColorHex(selectedCalendar?.color) }}
                onClick={() => setColor(null)}
                title="Use the calendar's colour"
              />
              {CALENDAR_COLOR_KEYS.map((key) => (
                <button
                  key={key}
                  type="button"
                  className={'event-form__color' + (color === key ? ' event-form__color--active' : '')}
                  style={{ background: CALENDAR_COLORS[key].hex }}
                  onClick={() => setColor(key)}
                  title={CALENDAR_COLORS[key].label}
                />
              ))}
            </div>
          </label>
        </div>

        {calendarLocked && (
          <p className="event-form__hint">
            This event lives on a Google calendar. Moving it to a different calendar isn’t supported yet — delete it
            and create a new one instead.
          </p>
        )}

        <div className="event-form__toggle-row">
          <button
            type="button"
            className={'event-form__toggle' + (!allDay ? ' event-form__toggle--active' : '')}
            onClick={() => setAllDay(false)}
          >
            Timed
          </button>
          <button
            type="button"
            className={'event-form__toggle' + (allDay ? ' event-form__toggle--active' : '')}
            onClick={() => setAllDay(true)}
          >
            All day
          </button>
        </div>

        <div className="event-form__row">
          <label className="form-field event-form__grow">
            Starts
            <div className="event-form__datetime">
              <input type="date" value={startDate} onChange={(e) => setStartDate(e.target.value)} />
              {!allDay && <input type="time" value={startTime} onChange={(e) => setStartTime(e.target.value)} />}
            </div>
          </label>
          <label className="form-field event-form__grow">
            Ends
            <div className="event-form__datetime">
              <input type="date" value={endDate} onChange={(e) => setEndDate(e.target.value)} />
              {!allDay && <input type="time" value={endTime} onChange={(e) => setEndTime(e.target.value)} />}
            </div>
          </label>
        </div>

        <label className="form-field">
          Repeats
          <select
            className="event-form__select"
            value={recurrence?.freq ?? 'none'}
            onChange={(changeEvent) => handleFreqChange(changeEvent.target.value as CalendarRecurrenceFreq | 'none')}
          >
            {FREQ_OPTIONS.map((option) => (
              <option key={option.value} value={option.value}>
                {option.label}
              </option>
            ))}
          </select>
        </label>

        {recurrence && (
          <div className="event-form__recurrence">
            <label className="form-field event-form__interval">
              Every
              <div className="event-form__interval-row">
                <input
                  type="number"
                  min={1}
                  max={99}
                  value={recurrence.interval}
                  onChange={(changeEvent) => patchRecurrence({ interval: Number(changeEvent.target.value) })}
                />
                <span>
                  {recurrence.freq === 'daily' && (recurrence.interval === 1 ? 'day' : 'days')}
                  {recurrence.freq === 'weekly' && (recurrence.interval === 1 ? 'week' : 'weeks')}
                  {recurrence.freq === 'monthly' && (recurrence.interval === 1 ? 'month' : 'months')}
                  {recurrence.freq === 'yearly' && (recurrence.interval === 1 ? 'year' : 'years')}
                </span>
              </div>
            </label>

            {recurrence.freq === 'weekly' && (
              <div className="form-field">
                On
                <div className="event-form__days">
                  {WEEKDAY_LABELS.map((label, day) => (
                    <button
                      key={label}
                      type="button"
                      className={
                        'event-form__day' + (recurrenceSummaryDays.includes(day) ? ' event-form__day--active' : '')
                      }
                      onClick={() => toggleWeekday(day)}
                    >
                      {label.slice(0, 2)}
                    </button>
                  ))}
                </div>
                <span className="event-form__hint">Leave all off to repeat on the event’s own weekday.</span>
              </div>
            )}

            <div className="form-field">
              Ends
              <div className="event-form__toggle-row">
                {(['never', 'count', 'until'] as RecurrenceEnd[]).map((option) => (
                  <button
                    key={option}
                    type="button"
                    className={'event-form__toggle' + (recurrenceEnd === option ? ' event-form__toggle--active' : '')}
                    onClick={() => setRecurrenceEnd(option)}
                  >
                    {option === 'never' ? 'Never' : option === 'count' ? 'After N' : 'On date'}
                  </button>
                ))}
              </div>
              {recurrenceEnd === 'count' && (
                <div className="event-form__interval-row">
                  <input
                    type="number"
                    min={1}
                    max={999}
                    value={recurrence.count || 1}
                    onChange={(changeEvent) => patchRecurrence({ count: Number(changeEvent.target.value) })}
                  />
                  <span>occurrences</span>
                </div>
              )}
              {recurrenceEnd === 'until' && (
                <input
                  type="date"
                  value={recurrence.untilMs ? toDateInput(recurrence.untilMs) : ''}
                  onChange={(changeEvent) =>
                    patchRecurrence({
                      // End of the chosen day, so an event on that date still counts.
                      untilMs: changeEvent.target.value
                        ? addDays(startOfDay(fromInputs(changeEvent.target.value, '00:00')), 1) - 1
                        : null
                    })
                  }
                />
              )}
            </div>
          </div>
        )}

        <div className="form-field">
          Notify me
          <div className="event-form__reminders">
            {REMINDER_PRESETS.map((preset) => (
              <button
                key={preset.minutes}
                type="button"
                className={
                  'event-form__reminder' + (reminders.includes(preset.minutes) ? ' event-form__reminder--active' : '')
                }
                onClick={() => toggleReminder(preset.minutes)}
              >
                {preset.label}
              </button>
            ))}
          </div>
          {reminders.length === 0 && <span className="event-form__hint">No notification for this event.</span>}
        </div>

        <div className="form-field">
          Linked tasks
          {linkedTasks.length > 0 && (
            <ul className="event-form__tasks">
              {linkedTasks.map((task) => (
                <li key={task.id} className="event-form__task">
                  <button
                    type="button"
                    className={
                      'event-form__task-name' + (task.status === 'finished' ? ' event-form__task-name--done' : '')
                    }
                    onClick={() => onOpenTask(task.id)}
                    title="Open in To-Do"
                  >
                    {task.status === 'finished' && <CheckIcon size={11} />}
                    {task.name}
                  </button>
                  <button
                    type="button"
                    className="event-form__task-remove"
                    onClick={() => setTaskIds((prev) => prev.filter((id) => id !== task.id))}
                    aria-label={`Unlink ${task.name}`}
                  >
                    ×
                  </button>
                </li>
              ))}
            </ul>
          )}
          <input
            value={taskQuery}
            onChange={(changeEvent) => setTaskQuery(changeEvent.target.value)}
            placeholder="Search tasks to link…"
          />
          {taskQuery.trim() !== '' && (
            <ul className="event-form__task-results">
              {taskMatches.length === 0 && <li className="event-form__task-empty">No matching tasks</li>}
              {taskMatches.map((task) => (
                <li key={task.id}>
                  <button
                    type="button"
                    className="event-form__task-result"
                    onClick={() => {
                      setTaskIds((prev) => [...prev, task.id])
                      setTaskQuery('')
                    }}
                  >
                    {task.name}
                  </button>
                </li>
              ))}
            </ul>
          )}
          {linkedTasks.length === 0 && taskQuery.trim() === '' && (
            <span className="event-form__hint">Attach the to-do items this event is for.</span>
          )}
        </div>

        <label className="form-field">
          Location
          <input
            value={location}
            onChange={(changeEvent) => setLocation(changeEvent.target.value)}
            placeholder="Add a place"
          />
        </label>

        <label className="form-field">
          Description
          <textarea
            rows={3}
            value={description}
            onChange={(changeEvent) => setDescription(changeEvent.target.value)}
            placeholder="Add details"
          />
        </label>

        <div className="event-form__preview" style={{ borderColor: effectiveColorHex }}>
          <span className="event-form__preview-dot" style={{ background: effectiveColorHex }} />
          <span>{title.trim() || 'Untitled event'}</span>
        </div>

        {validationError && <p className="event-form__error">{validationError}</p>}
      </div>
    </Modal>
  )
}
