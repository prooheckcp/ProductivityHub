import { useCallback, useEffect, useState } from 'react'
import type { JSX } from 'react'
import { Outlet, useLocation, useNavigate } from 'react-router-dom'
import Sidebar from '../components/Sidebar'
import DecorationOverlay from '../components/DecorationOverlay'
import { SidebarIcon, EyeIcon, EyeOffIcon } from '../components/icons'
import '../components/FloatingWidgets.css'
import { TimersProvider } from '../features/timers/TimersContext'
import { ClockProvider } from '../features/clock/ClockContext'
import ClockWidgets from '../features/clock/ClockWidgets'
import AchievementToast from '../features/achievements/AchievementToast'
import RecurringTaskToast from '../features/todo/RecurringTaskToast'
import EventReminderToast from '../features/calendar/EventReminderToast'
import CornerTimers from '../features/overlay/CornerTimers'
import './AppLayout.css'

const SIDEBAR_COLLAPSED_KEY = 'sidebarCollapsed'
const WALLPAPER_ONLY_KEY = 'wallpaperOnly'

export default function AppLayout(): JSX.Element {
  const [collapsed, setCollapsed] = useState(() => localStorage.getItem(SIDEBAR_COLLAPSED_KEY) === 'true')
  // "Wallpaper only" hides every panel so the animated theme has the screen to
  // itself. The toggle button is the one thing that stays, or there'd be no way
  // back short of restarting.
  const [wallpaperOnly, setWallpaperOnly] = useState(
    () => localStorage.getItem(WALLPAPER_ONLY_KEY) === 'true'
  )
  const navigate = useNavigate()
  const location = useLocation()
  // The wallpaper toggle belongs to Home only — it's a "sit back and watch the
  // theme" affordance, not a global control. It stays visible while wallpaper
  // mode is on regardless of route, otherwise anything that navigates away
  // (e.g. the overlay's open-timer deep link) would leave no way back.
  const showWallpaperToggle = location.pathname === '/' || wallpaperOnly

  // Open a pinned timer in its page — used both by the in-app corner cards and
  // by a card-body click on the floating overlay window (via IPC).
  const openTimer = useCallback(
    (kind: 'timer' | 'countdown', id: string): void => {
      if (kind === 'timer') navigate('/time-tracker', { state: { openTimerId: id } })
      else navigate('/clock/timers', { state: { openTimerId: id } })
    },
    [navigate]
  )

  useEffect(() => window.api.overlay.onOpenTimer(openTimer), [openTimer])

  function toggle(): void {
    setCollapsed((prev) => {
      const next = !prev
      localStorage.setItem(SIDEBAR_COLLAPSED_KEY, String(next))
      return next
    })
  }

  function toggleWallpaperOnly(): void {
    setWallpaperOnly((prev) => {
      const next = !prev
      localStorage.setItem(WALLPAPER_ONLY_KEY, String(next))
      return next
    })
  }

  return (
    <TimersProvider>
      <ClockProvider>
        <div
          className={
            'app-layout' +
            (collapsed ? ' app-layout--sidebar-collapsed' : '') +
            (wallpaperOnly ? ' app-layout--wallpaper-only' : '')
          }
        >
          <DecorationOverlay />
          <Sidebar onCollapse={toggle} />
          {collapsed && !wallpaperOnly && (
            <button
              type="button"
              className="app-layout__sidebar-show"
              onClick={toggle}
              aria-label="Show sidebar"
              title="Show sidebar"
            >
              <SidebarIcon size={18} />
            </button>
          )}
          {showWallpaperToggle && (
            <button
              type="button"
              className="app-layout__wallpaper-toggle"
              onClick={toggleWallpaperOnly}
              aria-pressed={wallpaperOnly}
              aria-label={wallpaperOnly ? 'Show the interface' : 'Hide the interface'}
              title={wallpaperOnly ? 'Show the interface' : 'Hide the interface and just watch the background'}
            >
              {wallpaperOnly ? <EyeIcon size={16} /> : <EyeOffIcon size={16} />}
            </button>
          )}
          <main className="app-layout__content">
            <Outlet />
          </main>
          <div className="floating-widgets">
            <CornerTimers variant="app" onOpenTimer={openTimer} />
            <ClockWidgets />
          </div>
          <AchievementToast />
          <RecurringTaskToast />
          <EventReminderToast />
        </div>
      </ClockProvider>
    </TimersProvider>
  )
}
