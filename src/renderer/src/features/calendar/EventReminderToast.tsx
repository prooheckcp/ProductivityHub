import { useEffect, useState } from 'react'
import type { JSX } from 'react'
import { useNavigate } from 'react-router-dom'
import type { CalendarReminder } from '@shared/types'
import { CalendarIcon } from '../../components/icons'
import './EventReminderToast.css'

type Toast = CalendarReminder & { key: string }

const VISIBLE_MS = 9000

// Mirrors AchievementToast / RecurringTaskToast: the main process broadcasts a
// reminder coming due and this shows it in-app. Lives in AppLayout rather than
// the Calendar page, so a reminder still lands while the user is on Notes or
// Stats — which is most of the point.
export default function EventReminderToast(): JSX.Element {
  const [toasts, setToasts] = useState<Toast[]>([])
  const navigate = useNavigate()

  useEffect(() => {
    return window.api.calendar.onReminder((reminder) => {
      setToasts((prev) => [
        ...prev,
        // The same event can legitimately fire twice (a 1-day and a 10-min
        // reminder), so the key includes the offset rather than just the id.
        { ...reminder, key: `${reminder.eventId}-${reminder.minutesBefore}-${reminder.startMs}` }
      ])
    })
  }, [])

  useEffect(() => {
    if (toasts.length === 0) return
    const timeout = setTimeout(() => setToasts((prev) => prev.slice(1)), VISIBLE_MS)
    return () => clearTimeout(timeout)
  }, [toasts])

  function dismiss(key: string): void {
    setToasts((prev) => prev.filter((toast) => toast.key !== key))
  }

  if (toasts.length === 0) return <></>

  return (
    <div className="event-toasts">
      {toasts.map((toast) => (
        <button
          type="button"
          key={toast.key}
          className="event-toast"
          onClick={() => {
            // Jump to the day the event is on, which is the thing you want to
            // see when a reminder tells you something is about to start.
            navigate('/calendar/day')
            dismiss(toast.key)
          }}
        >
          <span className="event-toast__badge">
            <CalendarIcon size={20} />
          </span>
          <span className="event-toast__text">
            <span className="event-toast__label">Upcoming event</span>
            <span className="event-toast__title">{toast.title}</span>
            <span className="event-toast__desc">{toast.detail}</span>
          </span>
        </button>
      ))}
    </div>
  )
}
