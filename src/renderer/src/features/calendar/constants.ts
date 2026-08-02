/** Mirrors LOCAL_CALENDAR_ID in main/store/calendar.ts. Duplicated rather than
 *  imported because the renderer can't reach into main-process modules, and this
 *  is a stable literal — the store bootstraps it and never renames it. */
export const LOCAL_DEFAULT_CALENDAR_ID = 'local-default'

/** localStorage key for whether alarm rings are drawn on the grid. A view
 *  preference, not user data, so it stays local to the machine. */
export const SHOW_ALARMS_KEY = 'calendarShowAlarms'

/** localStorage key for whether task deadlines are drawn on the grid. */
export const SHOW_TASKS_KEY = 'calendarShowTasks'
