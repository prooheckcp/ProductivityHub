// The calendar palette. Lives in `shared` because the renderer draws with it and
// the main process needs it to translate Google's colors (which are arbitrary
// hex/ids) into keys this app can store and re-render consistently.

export type CalendarColorKey =
  | 'indigo'
  | 'violet'
  | 'blue'
  | 'teal'
  | 'green'
  | 'lime'
  | 'amber'
  | 'orange'
  | 'red'
  | 'pink'
  | 'slate'

export const CALENDAR_COLORS: Record<CalendarColorKey, { label: string; hex: string }> = {
  indigo: { label: 'Indigo', hex: '#6366f1' },
  violet: { label: 'Violet', hex: '#8b5cf6' },
  blue: { label: 'Blue', hex: '#0ea5e9' },
  teal: { label: 'Teal', hex: '#14b8a6' },
  green: { label: 'Green', hex: '#16a34a' },
  lime: { label: 'Lime', hex: '#65a30d' },
  amber: { label: 'Amber', hex: '#f59e0b' },
  orange: { label: 'Orange', hex: '#f97316' },
  red: { label: 'Red', hex: '#e5484d' },
  pink: { label: 'Pink', hex: '#ec4899' },
  slate: { label: 'Slate', hex: '#64748b' }
}

export const CALENDAR_COLOR_KEYS = Object.keys(CALENDAR_COLORS) as CalendarColorKey[]

export const DEFAULT_CALENDAR_COLOR: CalendarColorKey = 'indigo'

export function calendarColorHex(key: string | null | undefined): string {
  if (key && key in CALENDAR_COLORS) return CALENDAR_COLORS[key as CalendarColorKey].hex
  return CALENDAR_COLORS[DEFAULT_CALENDAR_COLOR].hex
}

function parseHex(hex: string): [number, number, number] | null {
  const match = /^#?([0-9a-f]{6})$/i.exec(hex.trim())
  if (!match) return null
  const value = parseInt(match[1], 16)
  return [(value >> 16) & 255, (value >> 8) & 255, value & 255]
}

/** The palette entry closest to an arbitrary hex color. Google hands out its own
 *  colors (per-calendar backgroundColor, per-event colorId) and there's no
 *  mapping to ours, so "nearest" keeps a red calendar red instead of defaulting
 *  everything to indigo. Squared RGB distance is crude but entirely adequate for
 *  picking between eleven well-separated hues. */
export function nearestCalendarColor(hex: string | null | undefined): CalendarColorKey {
  const target = hex ? parseHex(hex) : null
  if (!target) return DEFAULT_CALENDAR_COLOR
  let best: CalendarColorKey = DEFAULT_CALENDAR_COLOR
  let bestDistance = Infinity
  for (const key of CALENDAR_COLOR_KEYS) {
    const candidate = parseHex(CALENDAR_COLORS[key].hex)
    if (!candidate) continue
    const distance =
      (candidate[0] - target[0]) ** 2 + (candidate[1] - target[1]) ** 2 + (candidate[2] - target[2]) ** 2
    if (distance < bestDistance) {
      bestDistance = distance
      best = key
    }
  }
  return best
}

// Google's fixed event-color palette, keyed by the `colorId` its API returns.
// Run through nearestCalendarColor so an event the user deliberately colored in
// Google keeps a recognisably similar color here.
const GOOGLE_EVENT_COLOR_HEX: Record<string, string> = {
  '1': '#7986cb',
  '2': '#33b679',
  '3': '#8e24aa',
  '4': '#e67c73',
  '5': '#f6c026',
  '6': '#f5511d',
  '7': '#039be5',
  '8': '#616161',
  '9': '#3f51b5',
  '10': '#0b8043',
  '11': '#d60000'
}

export function googleEventColor(colorId: string | null | undefined): CalendarColorKey | null {
  if (!colorId) return null
  const hex = GOOGLE_EVENT_COLOR_HEX[colorId]
  return hex ? nearestCalendarColor(hex) : null
}
