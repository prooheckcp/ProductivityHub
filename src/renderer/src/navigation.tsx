import type { JSX } from 'react'
import {
  AlarmIcon,
  AppsIcon,
  CalendarIcon,
  ChartIcon,
  ChecklistIcon,
  CodeIcon,
  HomeIcon,
  LeaderboardIcon,
  NoteIcon,
  SettingsIcon,
  TimerIcon,
  TrophyIcon
} from './components/icons'
import Home from './pages/Home'
import TimeTracker from './pages/TimeTracker'
import Todo from './pages/Todo'
import ProjectDetail from './pages/ProjectDetail'
import Clock from './pages/Clock'
import Calendar from './pages/Calendar'
import Stats from './pages/Stats'
import Achievements from './pages/Achievements'
import Leaderboard from './pages/Leaderboard'
import Notes from './pages/Notes'
import Settings from './pages/Settings'

// Name of the hover animation the sidebar plays on this entry's icon. The
// matching keyframes live in Sidebar.css, keyed off a `data-anim` attribute.
export type NavAnim = 'bob' | 'spin' | 'wobble' | 'pop' | 'tilt' | 'swing' | 'grow'

export type NavChild = {
  path: string
  /** Translation key (see i18n/locales) rather than literal text, so the
   * sidebar renders in the selected language. */
  labelKey: string
  icon: (props: { size?: number }) => JSX.Element
  anim?: NavAnim
}

export type NavItem = {
  path: string
  /** Translation key (see i18n/locales) rather than literal text, so the
   * sidebar renders in the selected language. */
  labelKey: string
  icon: (props: { size?: number }) => JSX.Element
  element: JSX.Element
  children?: NavChild[]
  anim?: NavAnim
}

// Add a new page by appending one entry here — the sidebar and router
// both read from this list, so nothing else needs to change.
export const NAV_ITEMS: NavItem[] = [
  { path: '/', labelKey: 'nav.home', icon: HomeIcon, element: <Home />, anim: 'bob' },
  { path: '/todo', labelKey: 'nav.todo', icon: ChecklistIcon, element: <Todo />, anim: 'pop' },
  { path: '/notes', labelKey: 'nav.notes', icon: NoteIcon, element: <Notes />, anim: 'tilt' },
  {
    path: '/calendar',
    labelKey: 'nav.calendar',
    icon: CalendarIcon,
    element: <Calendar />,
    anim: 'pop',
    children: [
      { path: '/calendar/month', labelKey: 'nav.calendarMonth', icon: CalendarIcon, anim: 'pop' },
      { path: '/calendar/week', labelKey: 'nav.calendarWeek', icon: CalendarIcon, anim: 'pop' },
      { path: '/calendar/day', labelKey: 'nav.calendarDay', icon: CalendarIcon, anim: 'pop' },
      { path: '/calendar/agenda', labelKey: 'nav.calendarSchedule', icon: ChecklistIcon, anim: 'tilt' }
    ]
  },
  {
    path: '/clock',
    labelKey: 'nav.clock',
    icon: AlarmIcon,
    element: <Clock />,
    anim: 'wobble',
    // Time Tracker leads the group, so clicking the section header lands there.
    children: [
      { path: '/time-tracker', labelKey: 'nav.timeTracker', icon: TimerIcon, anim: 'spin' },
      { path: '/clock/alarms', labelKey: 'nav.alarms', icon: AlarmIcon, anim: 'wobble' },
      { path: '/clock/timers', labelKey: 'nav.timers', icon: TimerIcon, anim: 'spin' }
    ]
  },
  {
    path: '/stats',
    labelKey: 'nav.stats',
    icon: ChartIcon,
    element: <Stats />,
    anim: 'grow',
    children: [
      { path: '/stats/timers', labelKey: 'nav.timers', icon: TimerIcon, anim: 'spin' },
      { path: '/stats/apps', labelKey: 'nav.apps', icon: AppsIcon, anim: 'pop' },
      { path: '/stats/todo', labelKey: 'nav.todo', icon: ChecklistIcon, anim: 'pop' },
      { path: '/stats/code', labelKey: 'nav.code', icon: CodeIcon, anim: 'tilt' }
    ]
  },
  { path: '/achievements', labelKey: 'nav.achievements', icon: TrophyIcon, element: <Achievements />, anim: 'swing' },
  {
    path: '/leaderboard',
    labelKey: 'nav.leaderboards',
    icon: LeaderboardIcon,
    element: <Leaderboard />,
    anim: 'grow',
    children: [
      { path: '/leaderboard/code', labelKey: 'nav.code', icon: CodeIcon, anim: 'tilt' },
      { path: '/leaderboard/devtools', labelKey: 'nav.devtools', icon: SettingsIcon, anim: 'spin' },
      { path: '/leaderboard/games', labelKey: 'nav.games', icon: TrophyIcon, anim: 'swing' }
    ]
  }
]

// Pinned to the bottom of the sidebar, separate from the main page list.
export const SECONDARY_NAV_ITEMS: NavItem[] = [
  { path: '/settings', labelKey: 'nav.settings', icon: SettingsIcon, element: <Settings />, anim: 'spin' }
]

// Reachable by navigation (e.g. from within To-Do or a Home quick link), but
// not shown as their own sidebar entry.
export const EXTRA_ROUTES: { path: string; element: JSX.Element }[] = [
  { path: '/time-tracker', element: <TimeTracker /> },
  { path: '/todo/:projectId', element: <ProjectDetail /> },
  { path: '/stats/:category', element: <Stats /> },
  { path: '/clock/:view', element: <Clock /> },
  { path: '/calendar/:view', element: <Calendar /> },
  { path: '/leaderboard/:category', element: <Leaderboard /> }
]
