/* eslint-disable @typescript-eslint/no-explicit-any */
// Golden harness: runs the real TypeScript over synthetic fixture data in the
// current TZ and writes inputs + expected outputs as JSON. Invoked by
// generate.mjs as: node bundle.cjs <outDir> <tz> [common]
import { G } from './stubs/state'
import { mkdirSync, writeFileSync } from 'node:fs'
import path from 'node:path'

// ---- deterministic clock -----------------------------------------------------------
const RealDate = Date
class PinnedDate extends RealDate {
  constructor(...args: any[]) {
    if (args.length === 0) super(G.now)
    else super(...(args as [any]))
  }
  static now(): number {
    return G.now
  }
}
;(globalThis as any).Date = PinnedDate

import { currentElapsedMs, currentRemainingMs } from '../../../src/shared/timeMath'
import {
  describeCalendarRecurrence,
  expandOccurrences,
  nextOccurrenceAfter,
  toRRuleLines
} from '../../../src/shared/calendarRecurrence'
import { calendarColorHex, nearestCalendarColor, googleEventColor, CALENDAR_COLORS } from '../../../src/shared/calendarColors'
import { countryName, countryFlag, detectCountryCode, COUNTRIES } from '../../../src/shared/countries'
import { EXTENSION_LANGUAGE_MAP, isTrackedLanguage, languageForFile } from '../../../src/shared/languageExtensions'
import { LANGUAGES, detectSystemLanguage, resolveLanguage, isSupportedLanguage } from '../../../src/shared/languages'
import { matchAppToItem, categoryForItem, DEV_TOOLS, GAMES } from '../../../src/shared/appLeaderboardCatalog'
import { randomUsername } from '../../../src/shared/usernames'
import { computeTotalTrackedMs, pickSyncedSettings } from '../../../src/shared/syncBundle'
import { lookupExplicitCategory, lookupKnownCategory } from '../../../src/shared/appCategories'
import { ACHIEVEMENT_DEFS, describeAchievements } from '../../../src/shared/achievements'
import { getStats, getTodoStats, getCodeStats } from '../../../src/main/stats'
import { buildIntervalDetail } from '../../../src/main/intervalDetail'
import { getAppDetail } from '../../../src/main/appDetailStats'
import { getLanguageDetail } from '../../../src/main/codeDetailStats'
import { getTimerDetail } from '../../../src/main/timerDetailStats'
import { getHomeSummary } from '../../../src/main/homeSummary'
import { getAppCategory, formatCategory } from '../../../src/main/appCategory'
import { getAchievementProgress } from '../../../src/main/store/achievements'
import { listTasks, listProjects, listCategories } from '../../../src/main/store/todo'
import { listTimers, listTimerSessions } from '../../../src/main/store/timers'
import { listAppUsageSessions } from '../../../src/main/store/appUsage'
import { listCodingSessions } from '../../../src/main/store/codeSessions'
import { listImportedCodingDays } from '../../../src/main/store/importedCoding'
import { listNotes } from '../../../src/main/store/notes'
import { listAlarms, listCountdownTimers } from '../../../src/main/store/clock'
import { listCalendars, listEvents } from '../../../src/main/store/calendar'
import { checkClock } from '../../../src/main/clockWatcher'
import { checkDeadlines } from '../../../src/main/deadlineNotifier'
import { checkRecurring } from '../../../src/main/recurringTaskWatcher'
import { checkRunningTimers } from '../../../src/main/timerTaskWatcher'
import { checkReminders, describeLead, formatEventTime } from '../../../src/main/calendarWatcher'
import * as appTracker from '../../../src/main/appTracker'
import * as codeTracker from '../../../src/main/codeTracker'
import { isoWeekKey, pushLeaderboard, pushAppLeaderboard, bundleHasData } from '../../../src/renderer/src/sync/syncEngine'
import { loadAppItemUsage, loadCodeItemUsage, __resetCaches } from '../../../src/renderer/src/leaderboard/leaderboardUsage'
import * as grid from '../../../src/renderer/src/features/calendar/calendarGrid'

const [, , outDir, tz, commonFlag] = process.argv
const tzTag = tz.replace(/\//g, '_')

function write(dir: string, name: string, data: unknown): void {
  const full = path.join(outDir, dir)
  mkdirSync(full, { recursive: true })
  writeFileSync(path.join(full, `${name}.json`), JSON.stringify(data))
}

// ---- helpers ---------------------------------------------------------------------------

function mulberry32(seed: number): () => number {
  let a = seed >>> 0
  return () => {
    a = (a + 0x6d2b79f5) >>> 0
    let t = a
    t = Math.imul(t ^ (t >>> 15), t | 1)
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61)
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296
  }
}
let rnd = mulberry32(20261208)
const randInt = (lo: number, hi: number): number => lo + Math.floor(rnd() * (hi - lo + 1))
const pick = <T>(arr: T[]): T => arr[Math.floor(rnd() * arr.length)]
const L = (y: number, mo: number, d: number, h = 0, mi = 0, s = 0, ms = 0): number =>
  new Date(y, mo, d, h, mi, s, ms).getTime()
const MIN = 60_000
const HOUR = 60 * MIN
const DAY = 24 * HOUR
const clone = <T>(v: T): T => JSON.parse(JSON.stringify(v))
const setFile = (name: string, data: unknown): void => {
  G.files[name] = JSON.stringify(data)
}

function resetStores(): void {
  G.files = {}
  G.log = []
  G.logging = false
  G.uuid = 0
  G.liveApp = null
  G.liveCoding = null
}

// ===================================================================================
// Common (time-zone independent) fixtures
// ===================================================================================

async function writeCommon(): Promise<void> {
  // timeMath
  const timeMath: any[] = []
  for (const runningSince of [null, 1_000, 5_000, 9_999_999]) {
    for (const now of [0, 4_000, 10_000_000]) {
      const timer = { accumulatedMs: 1234, runningSince }
      timeMath.push({ kind: 'elapsed', timer, now, out: currentElapsedMs(timer, now) })
    }
  }
  for (const status of ['idle', 'running', 'paused', 'finished']) {
    for (const endsAt of [null, 5_000, 20_000]) {
      for (const now of [0, 10_000, 30_000]) {
        const timer = { remainingMs: 7777, endsAt, status }
        timeMath.push({ kind: 'remaining', timer, now, out: currentRemainingMs(timer, now) })
      }
    }
  }

  // colours
  const colorKeys = [null, '', 'bogus', 'INDIGO', ...Object.keys(CALENDAR_COLORS)]
  const hexes = [null, '', '#zzzzzz', '123', '#12345', '  #E5484D  ', 'e5484d', '#FFFFFF', '#000000', '#7986cb']
  for (let i = 0; i < 60; i++) hexes.push('#' + randInt(0, 0xffffff).toString(16).padStart(6, '0'))
  const colorIds = [null, '', '0', '12', ...Array.from({ length: 11 }, (_, i) => String(i + 1))]
  const colors = {
    hex: colorKeys.map((key) => ({ key, out: calendarColorHex(key) })),
    nearest: hexes.map((hex) => ({ hex, out: nearestCalendarColor(hex) })),
    google: colorIds.map((id) => ({ id, out: googleEventColor(id) }))
  }

  // countries
  const codes = [null, '', 'XX', 'us', 'USA', ...COUNTRIES.map((c) => c.code)]
  const tags = ['en-US', 'ja-JP', 'pt-BR', 'zh-Hant-TW', 'en', 'en_US', 'es-419', 'fr-XX', 'de-de', 'sr-Latn-RS', '', 'x', 'en-GB-oxendict']
  const countries = {
    list: COUNTRIES,
    names: codes.map((code) => ({ code, out: countryName(code) })),
    flags: codes.map((code) => ({ code, out: countryFlag(code) })),
    locale: tags.map((tag) => {
      ;(globalThis as any).navigator = { language: tag, languages: [tag] }
      return { tag, out: detectCountryCode() }
    })
  }

  // languages
  const tagLists = [[], ['ja-JP'], ['fr-FR', 'pt_BR'], ['ZH-hans', 'en'], ['de', 'it'], ['', 'es-419']]
  const settings = [null, '', 'ja', 'xx', 'EN']
  const languages: any = { list: LANGUAGES, detect: [], resolve: [], supported: [] }
  for (const list of tagLists) {
    ;(globalThis as any).navigator = { languages: list.slice(0, -1), language: list[list.length - 1] ?? '' }
    const effective = [...list.slice(0, -1), list[list.length - 1] ?? '']
    languages.detect.push({ tags: effective, out: detectSystemLanguage() })
    for (const setting of settings) languages.resolve.push({ tags: effective, setting, out: resolveLanguage(setting) })
  }
  for (const v of settings) languages.supported.push({ value: v, out: isSupportedLanguage(v) })

  // language extensions
  const files = [
    'index.ts', 'App.TSX', 'main.py', 'game.luau', 'Dockerfile', 'path/to/dockerfile', 'C:\\proj\\Dockerfile', '.bashrc',
    'Makefile', 'archive.tar.gz', 'weird.', 'noext', 'src/a.b/c', 'x.unknownext', 'README.MD', 'a.hpp', 'b.M', 'lib.rs'
  ]
  const fallbacks = [undefined, '', 'plaintext', 'luau', 'Typescript']
  const languageExtensions = {
    map: Object.entries(EXTENSION_LANGUAGE_MAP),
    tracked: ['TypeScript', 'Other', 'Plain Text', 'Dockerfile', 'typescript', 'Luau', ''].map((l) => ({ language: l, out: isTrackedLanguage(l) })),
    files: files.flatMap((file) => fallbacks.map((fb) => ({ file, fallback: fb ?? null, out: languageForFile(file, fb) })))
  }

  // leaderboard catalog
  const appNames = [
    null, '', '   ', 'Code', 'code', ' Visual Studio Code ', 'Xcode', 'xcode-beta', 'Code - Insiders', 'Roblox Studio',
    'RobloxStudio', 'Roblox', 'RobloxPlayer', 'League of Legends', 'LeagueClient', 'Steam', 'steamwebhelper',
    'Unity Hub', 'Unity', 'Counter-Strike 2', 'cs2', 'Notepad++', 'Google Chrome', 'Warp', 'Windows Terminal',
    'Minecraft Launcher', 'The Sims 4', 'Grand Theft Auto V', 'Docker Desktop', 'iTerm2', 'Terminal', 'Finder'
  ]
  const items = [...DEV_TOOLS.map((t) => t.name), ...GAMES.map((g) => g.name), 'Nope', '']
  const catalog = {
    devTools: DEV_TOOLS,
    games: GAMES,
    match: appNames.map((name) => ({ name, out: matchAppToItem(name) })),
    items: items.map((item) => ({ item, out: categoryForItem(item) }))
  }

  // usernames
  const realRandom = Math.random
  const usernames: any[] = []
  for (let i = 0; i < 30; i++) {
    const seq = [rnd(), rnd(), rnd()]
    if (i === 0) seq.splice(0, 3, 0, 0, 0)
    if (i === 1) seq.splice(0, 3, 0.999999, 0.999999, 0.999999)
    let k = 0
    Math.random = () => seq[k++]
    usernames.push({ random: seq, out: randomUsername() })
  }
  Math.random = realRandom

  // sync bundle
  const sessionsOf = (n: number): any[] => Array.from({ length: n }, () => ({ durationMs: randInt(0, 5 * HOUR) }))
  const syncBundle = {
    total: [0, 1, 7, 50].map((n) => {
      const b = { timerSessions: sessionsOf(n), appUsageSessions: sessionsOf(n * 2), codingSessions: sessionsOf(n + 3) }
      return { bundle: b, out: computeTotalTrackedMs(b) }
    }),
    synced: pickSyncedSettings({ backgroundGradient: 'sunset', font: 'mono', textColor: '#fff', launchAtLogin: true, showTimerOverlay: false, language: 'ja' } as any),
    hasData: [
      {}, { timers: [] }, { timers: [{}] }, { notes: [{}] }, { categories: [{}] }, { countdownTimers: [{}] }, { calendarEvents: [{}] }
    ].map((bundle) => ({ bundle, out: bundleHasData(bundle as any) }))
  }

  // ISO week keys and UTC day strings
  const isoWeeks: any[] = []
  for (let t = Date.UTC(2019, 11, 20); t < Date.UTC(2033, 0, 10); t += 3 * DAY + 7 * HOUR + 13 * MIN) {
    isoWeeks.push({ t, week: isoWeekKey(new Date(t)), day: new Date(t).toISOString().slice(0, 10) })
  }
  for (const y of [2020, 2021, 2024, 2025, 2026, 2027, 2032]) {
    for (const [m, d] of [[0, 1], [0, 3], [0, 4], [11, 28], [11, 29], [11, 31]]) {
      for (const h of [0, 23]) {
        const t = Date.UTC(y, m, d, h, 59, 59, 999)
        isoWeeks.push({ t, week: isoWeekKey(new Date(t)), day: new Date(t).toISOString().slice(0, 10) })
      }
    }
  }

  // appCategory chain
  const appCategory: any = { format: [], resolve: [] }
  for (const raw of ['public.app-category.developer-tools', 'public.app-category.games', 'productivity', '', '.', 'a.b.c', 'x.Ünicode']) {
    appCategory.format.push({ raw, out: formatCategory(raw) })
  }
  const catNames = ['Safari', 'Code', 'Steam', 'Minecraft', 'MyApp', 'Unknown Tool', 'Slack', 'Spotify', 'Xcode', 'Figma', 'Discord', 'Notion']
  const mdlsOptions = [null, '(null)', '', 'public.app-category.productivity', 'public.app-category.games\n']
  let caseNo = 0
  for (const name of catNames) {
    for (const mdls of mdlsOptions) {
      for (const withPath of [true, false]) {
        caseNo++
        const appPath = withPath ? `/Applications/${name}-${caseNo}.app` : null
        if (appPath) G.mdls[appPath] = mdls
        const out = await getAppCategory(`${name}`, appPath)
        // the mdls output runCommand hands back: trimmed stdout, or null when the command failed
        const mdlsOutput = mdls === null ? null : mdls.trim()
        appCategory.resolve.push({
          appName: name,
          appPath,
          explicit: lookupExplicitCategory(name),
          known: lookupKnownCategory(name),
          mdls: appPath ? mdlsOutput : null,
          out
        })
        // getAppCategory caches by name when there is no path; vary the name next time
        if (!withPath) break
      }
    }
  }

  // heartbeat request parsing (through the real HTTP handler)
  const heartbeat: any[] = []
  const bodies = [
    '{"filePath":"/p/a.ts","fileName":"a.ts","projectName":"P","language":"typescript"}',
    '{"filePath":"/p/b.luau","language":"plaintext"}',
    '{"filePath":"C:\\\\x\\\\Dockerfile","language":"dockerfile","projectName":null}',
    '{"filePath":"/p/c.py","fileName":"","language":"python","projectName":""}',
    '{"filePath":"","language":"python"}',
    '{"filePath":"/p/d.go"}',
    '{"language":"go"}',
    'not json',
    '{}',
    '{"filePath":"/p/dir/","language":"text"}'
  ]
  for (const body of bodies) {
    codeTracker.resetCodeTracking()
    G.now = 1_800_000_000_000
    const req: any = new (await import('node:events')).EventEmitter()
    req.method = 'POST'
    req.url = '/heartbeat'
    let status = 0
    let text = ''
    const res: any = {
      headersSent: false,
      writeHead(code: number) {
        status = code
        return { end: (t?: string) => (text = t ?? '') }
      }
    }
    const done = codeTracker.handleRequest(req, res)
    req.emit('data', Buffer.from(body))
    req.emit('end')
    await done
    heartbeat.push({ body, status, text: status === 400 && text.startsWith('Missing') ? text : null, current: codeTracker.currentCodingSession() })
  }
  codeTracker.resetCodeTracking()

  write('common', 'common', {
    timeMath, colors, countries, languages, languageExtensions, catalog, usernames, syncBundle, isoWeeks, appCategory, heartbeat
  })
}

// ===================================================================================
// Per-time-zone dataset
// ===================================================================================

const APPS: [string, string | null][] = [
  ['Code', '/Applications/Visual Studio Code.app'],
  ['Google Chrome', '/Applications/Google Chrome.app'],
  ['Safari', '/Applications/Safari.app'],
  ['Slack', '/Applications/Slack.app'],
  ['Xcode', '/Applications/Xcode.app'],
  ['Steam', '/Applications/Steam.app'],
  ['League of Legends', '/Applications/League of Legends.app'],
  ['iTerm2', '/Applications/iTerm.app'],
  ['Code - Insiders', '/Applications/Code - Insiders.app'],
  ['Finder', null],
  ['Minecraft', '/Applications/Minecraft.app'],
  ['Roblox Studio', '/Applications/RobloxStudio.app'],
  ['Figma', '/Applications/Figma.app'],
  ['Notes', ''],
  ['Spotify', '/Applications/Spotify.app']
]
const CATEGORY_MAP: Record<string, string | null> = {
  Code: 'Developer-tools',
  'Google Chrome': 'Productivity',
  Safari: 'Productivity',
  Slack: 'Business',
  Xcode: 'Developer-tools',
  Steam: 'Games',
  'League of Legends': 'Games',
  Minecraft: 'Games',
  Spotify: 'Music',
  Notes: '',
  'Roblox Studio': 'Developer-tools'
}
const FILES: { filePath: string; fileName: string; projectName: string | null; language: string }[] = [
  { filePath: '/w/hub/src/main/stats.ts', fileName: 'stats.ts', projectName: 'ProductivityHub', language: 'TypeScript' },
  { filePath: '/w/hub/src/renderer/App.tsx', fileName: 'App.tsx', projectName: 'ProductivityHub', language: 'TypeScript' },
  { filePath: '/w/hub/native/core/a.cpp', fileName: 'a.cpp', projectName: 'ProductivityHub', language: 'C++' },
  { filePath: '/w/game/src/server/main.luau', fileName: 'main.luau', projectName: 'roblox-game', language: 'Luau' },
  { filePath: '/w/game/README.md', fileName: 'README.md', projectName: 'roblox-game', language: 'Markdown' },
  { filePath: '/w/ml/train.py', fileName: 'train.py', projectName: 'ml', language: 'Python' },
  { filePath: '/tmp/scratch.txt', fileName: 'scratch.txt', projectName: null, language: 'Plaintext' },
  { filePath: '/tmp/notes', fileName: 'notes', projectName: null, language: 'Other' },
  { filePath: '/w/infra/Dockerfile', fileName: 'Dockerfile', projectName: '', language: 'Dockerfile' },
  { filePath: '/w/infra/config.json', fileName: 'config.json', projectName: 'infra', language: 'JSON' },
  { filePath: '/w/hub/src/x.ts', fileName: 'x.ts', projectName: 'ProductivityHub', language: ' TypeScript ' }
]

function buildDataset(): any {
  const start = L(2025, 8, 1)
  const end = L(2026, 10, 20)
  const span = end - start
  const at = (): number => start + Math.floor(rnd() * span)

  const timers = Array.from({ length: 8 }, (_, i) => ({
    id: `t${i + 1}`,
    name: `Timer ${i + 1}`,
    description: i % 2 ? 'desc' : '',
    imagePath: null,
    createdAt: start - (i + 1) * DAY,
    updatedAt: start + i * 17 * DAY + i * 1000,
    accumulatedMs: randInt(0, 50 * HOUR),
    runningSince: null as number | null,
    lastResetAt: null
  }))
  const timerIds = [...timers.map((t) => t.id), 'tdel1', 'tdel2']
  const timerSessions: any[] = []
  const pushTimer = (startedAt: number, durationMs: number, timerId: string, name?: string): void => {
    timerSessions.push({
      id: `ts${timerSessions.length + 1}`,
      timerId,
      timerName: name ?? (rnd() < 0.2 ? `Old name of ${timerId}` : `Timer ${timerId.slice(1)}`),
      startedAt,
      endedAt: startedAt + durationMs,
      durationMs
    })
  }
  for (let i = 0; i < 420; i++) pushTimer(at(), randInt(MIN, 5 * HOUR), pick(timerIds))
  // crossing local midnight
  for (let i = 0; i < 24; i++) {
    const day = at()
    const d = new Date(day)
    pushTimer(L(d.getFullYear(), d.getMonth(), d.getDate(), 23, randInt(0, 59)), randInt(30 * MIN, 3 * HOUR), pick(timerIds))
  }
  // crossing DST transitions (New York) and the same wall clock in Tokyo
  pushTimer(L(2026, 2, 8, 1, 0), 3 * HOUR, 't1', 'DST spring')
  pushTimer(L(2026, 10, 1, 0, 30), 3 * HOUR, 't2', 'DST fall')
  pushTimer(L(2025, 10, 2, 1, 15), 2 * HOUR, 'tdel1', 'Deleted timer old')
  timerSessions.sort((a, b) => a.startedAt - b.startedAt)

  const appUsageSessions: any[] = []
  for (let i = 0; i < 900; i++) {
    const [appName, appPath] = pick(APPS)
    const startedAt = at()
    const durationMs = rnd() < 0.8 ? randInt(1000, 60_000) : randInt(60_000, 2 * HOUR)
    appUsageSessions.push({
      id: `as${i + 1}`,
      appName,
      appPath: appName === 'Steam' && rnd() < 0.5 ? null : appPath,
      startedAt,
      endedAt: startedAt + durationMs,
      durationMs
    })
  }
  for (let i = 0; i < 20; i++) {
    const d = new Date(at())
    const startedAt = L(d.getFullYear(), d.getMonth(), d.getDate(), 23, 59, randInt(0, 59))
    const [appName, appPath] = pick(APPS)
    appUsageSessions.push({ id: `asm${i}`, appName, appPath, startedAt, endedAt: startedAt + 90_000, durationMs: 90_000 })
  }
  appUsageSessions.sort((a, b) => a.startedAt - b.startedAt)

  const codingSessions: any[] = []
  for (let i = 0; i < 520; i++) {
    const f = pick(FILES)
    const startedAt = at()
    const durationMs = rnd() < 0.85 ? randInt(1000, 60_000) : randInt(60_000, 40 * MIN)
    codingSessions.push({ id: `cs${i + 1}`, ...f, startedAt, endedAt: startedAt + durationMs, durationMs })
  }
  for (let i = 0; i < 15; i++) {
    const d = new Date(at())
    const startedAt = L(d.getFullYear(), d.getMonth(), d.getDate(), 23, 59, 30)
    const f = pick(FILES)
    codingSessions.push({ id: `csm${i}`, ...f, startedAt, endedAt: startedAt + 60_000, durationMs: 60_000 })
  }
  codingSessions.sort((a, b) => a.startedAt - b.startedAt)

  const importedCodingDays: any[] = []
  const langs = ['TypeScript', 'Python', 'Luau', 'Other', 'C++', 'Go', 'Plain Text', 'JSON']
  for (let i = 0; i < 160; i++) {
    const d = new Date(L(2024, 5, 1) + Math.floor(rnd() * 600) * DAY)
    const date = `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`
    importedCodingDays.push({ date, language: pick(langs), ms: rnd() < 0.05 ? 0 : randInt(MIN, 6 * HOUR) })
  }
  importedCodingDays.push(
    { date: '2025-03-09', language: 'TypeScript', ms: 20 * HOUR },
    { date: '2025-03-09', language: 'Python', ms: 9 * HOUR + 123 },
    { date: '2025-03-09', language: 'Go', ms: 7 * HOUR + 7 },
    { date: '2025-11-02', language: 'Luau', ms: 3 * HOUR },
    { date: '2025-00-10', language: 'TypeScript', ms: HOUR },
    { date: 'garbage', language: 'TypeScript', ms: HOUR },
    { date: '2025-7-4', language: 'Python', ms: HOUR },
    { date: '2025-02-31', language: 'Go', ms: HOUR },
    { date: '2026-11-17', language: 'TypeScript', ms: 2 * HOUR },
    { date: '2026-11-18', language: 'Python', ms: -5 }
  )

  const projects = [
    { id: 'p1', name: 'Website', description: '', imagePath: null, sprintSizeDays: null, sprintStartDate: null, createdAt: start, updatedAt: start },
    { id: 'p2', name: 'Thesis', description: '', imagePath: null, sprintSizeDays: 14, sprintStartDate: start, createdAt: start, updatedAt: start },
    { id: 'p3', name: 'Home', description: '', imagePath: null, sprintSizeDays: null, sprintStartDate: null, createdAt: start, updatedAt: start }
  ]
  const categories = [
    { id: 'c1', projectId: 'p1', name: 'Todo', order: 0, createdAt: start, updatedAt: start },
    { id: 'c2', projectId: 'p1', name: 'Done', order: 1, createdAt: start, updatedAt: start },
    { id: 'c3', projectId: 'p2', name: 'Writing', order: 0, createdAt: start, updatedAt: start },
    { id: 'c4', projectId: 'p3', name: 'Chores', order: 0, createdAt: start, updatedAt: start },
    { id: 'c5', projectId: 'pX', name: 'Orphan', order: 0, createdAt: start, updatedAt: start }
  ]
  const statuses = ['todo', 'in_progress', 'under_review', 'finished', 'finished']
  const tasks = Array.from({ length: 60 }, (_, i) => {
    const status = pick(statuses)
    return {
      id: `k${i + 1}`,
      categoryId: pick(['c1', 'c2', 'c3', 'c4', 'c5', 'cMissing']),
      parentTaskId: null,
      name: `Task ${i + 1}`,
      description: '',
      images: [],
      priority: pick(['low', 'medium', 'high', 'urgent']),
      status,
      statusChangedAt: status === 'finished' && rnd() < 0.1 ? null : at(),
      deadline: rnd() < 0.5 ? at() : null,
      estimatedMs: null,
      accumulatedMs: 0,
      runningSince: null,
      deadlineNotifiedAt: null,
      sprintNumber: null,
      linkedTimerId: null,
      timerTargetMs: null,
      recurrence: null,
      completionCount: 0,
      lastCompletedAt: null,
      nextDueAt: null,
      order: i,
      createdAt: start,
      updatedAt: start
    }
  })
  const notes = Array.from({ length: 6 }, (_, i) => ({
    id: `n${i + 1}`,
    title: `Note ${i + 1}`,
    color: null,
    groupId: null,
    order: i,
    blocks: [],
    createdAt: start,
    updatedAt: i === 4 ? start + 5 * DAY : start + ((i * 37) % 6) * DAY
  }))
  const unlocked: Record<string, number> = {}
  ACHIEVEMENT_DEFS.slice(0, 7).forEach((def, i) => {
    unlocked[def.id] = start + ((i * 5) % 7) * DAY
  })
  const achievements = {
    timersCreated: 7,
    tasksCompleted: 23,
    devToolsMs: 40 * HOUR,
    timerUsageMs: 90 * HOUR,
    codingMs: 33 * HOUR,
    notesCreated: 6,
    noteCellsCreated: 40,
    gamingMs: 3 * HOUR,
    unlocked
  }
  return { timers, timerSessions, appUsageSessions, codingSessions, importedCodingDays, projects, categories, tasks, notes, achievements }
}

function seedDataset(ds: any): void {
  setFile('timers.json', ds.timers)
  setFile('timer-sessions.json', ds.timerSessions)
  setFile('app-usage-sessions.json', ds.appUsageSessions)
  setFile('coding-sessions.json', ds.codingSessions)
  setFile('imported-coding.json', ds.importedCodingDays)
  setFile('projects.json', ds.projects)
  setFile('categories.json', ds.categories)
  setFile('tasks.json', ds.tasks)
  setFile('notes.json', ds.notes)
  setFile('achievements.json', ds.achievements)
}

// Per-"now" state: running timers and the trackers' live sessions.
function nowStates(): any[] {
  const nows = [
    { name: 'mid-nov', now: L(2026, 10, 18, 14, 23, 17, 123), live: true },
    { name: 'dst-spring', now: L(2026, 2, 8, 9, 15), live: true },
    { name: 'dst-fall', now: L(2026, 10, 1, 23, 59, 59, 999), live: true },
    { name: 'new-year', now: L(2026, 0, 1, 0, 30), live: false },
    { name: 'month-start', now: L(2026, 5, 1, 0, 0, 0, 1), live: true },
    { name: 'early-morning', now: L(2026, 6, 15, 3, 7, 45), live: true }
  ]
  return nows.map((n) => ({
    name: n.name,
    now: n.now,
    running: n.live ? { t3: n.now - 2 * HOUR, t5: n.now - 26 * HOUR - 7 } : {},
    liveApp: n.live ? { appName: 'Code', appPath: '/Applications/Visual Studio Code.app', startedAt: n.now - 45_000 } : null,
    liveCoding: n.live
      ? { filePath: '/w/hub/src/main/stats.ts', fileName: 'stats.ts', projectName: 'ProductivityHub', language: 'TypeScript', startedAt: n.now - 30_000 }
      : null
  }))
}

function applyNowState(ds: any, st: any): void {
  G.now = st.now
  const timers = clone(ds.timers)
  for (const t of timers) t.runningSince = st.running[t.id] ?? null
  setFile('timers.json', timers)
  G.liveApp = st.liveApp
  G.liveCoding = st.liveCoding
}

async function writeStats(ds: any): Promise<void> {
  resetStores()
  seedDataset(ds)
  G.categoryOf = (name) => (name in CATEGORY_MAP ? CATEGORY_MAP[name] : null)
  const states = nowStates()
  const dataset = {
    timers: listTimers(),
    timerSessions: listTimerSessions(),
    appUsageSessions: listAppUsageSessions(),
    codingSessions: listCodingSessions(),
    importedCodingDays: listImportedCodingDays(),
    projects: listProjects(),
    categories: listCategories(),
    tasks: listTasks(),
    notes: listNotes(),
    categoryMap: CATEGORY_MAP
  }

  const queries: any[] = []
  for (const range of ['1d', '7d', '30d', 'all']) queries.push({ range })
  queries.push({ range: 'custom', startMs: L(2026, 2, 1), endMs: L(2026, 2, 31, 23, 59, 59, 999) })
  queries.push({ range: 'custom', endMs: L(2026, 0, 1) })
  queries.push({ range: 'custom', startMs: L(2026, 9, 25) })
  queries.push({ range: 'custom', startMs: L(2026, 10, 1), endMs: L(2026, 10, 2) })
  queries.push({ range: 'custom', startMs: L(2026, 2, 8), endMs: L(2026, 2, 9) })
  const categoryQueries = [
    { range: 'all', category: 'Games' },
    { range: '7d', category: 'Uncategorized' },
    { range: '30d', category: '' },
    { range: 'all', category: 'Nonexistent' },
    { range: '1d', category: 'Developer-tools' }
  ]

  const stats: any[] = []
  const todo: any[] = []
  const code: any[] = []
  const details: any[] = []
  const home: any[] = []
  const leaderboard: any[] = []
  for (const st of states) {
    applyNowState(ds, st)
    for (const q of [...queries, ...categoryQueries]) stats.push({ state: st.name, query: q, out: await getStats(q) })
    for (const q of queries) todo.push({ state: st.name, query: q, out: getTodoStats(q) })
    for (const q of queries) code.push({ state: st.name, query: q, out: getCodeStats(q) })
    for (const range of ['today', 'week', 'month', 'year', 'all']) {
      for (const app of ['Code', 'Steam', 'Notes', 'Finder', 'Nope']) {
        details.push({ state: st.name, kind: 'app', name: app, range, out: getAppDetail(app, range as any) })
      }
      for (const timer of ['t1', 't3', 't5', 'tdel1', 'nope']) {
        details.push({ state: st.name, kind: 'timer', name: timer, range, out: getTimerDetail(timer, range as any) })
      }
      for (const lang of ['TypeScript', 'Python', 'Luau', 'Plaintext', 'Dockerfile', 'Go']) {
        details.push({ state: st.name, kind: 'language', name: lang, range, out: getLanguageDetail(lang, range as any) })
      }
    }
    const achievementSummaries = describeAchievements(getAchievementProgress())
    home.push({ state: st.name, achievements: achievementSummaries, out: getHomeSummary() })

    // leaderboard rows and local item usage
    G.upserts = []
    const bundle: any = { codingSessions: listCodingSessions(), appUsageSessions: listAppUsageSessions() }
    await pushLeaderboard('user-1', bundle)
    await pushAppLeaderboard('user-1', bundle)
    const codingRows = G.upserts.find((u) => u.table === 'coding_leaderboard')?.rows ?? []
    const appRows = G.upserts.find((u) => u.table === 'app_leaderboard')?.rows ?? []
    ;(globalThis as any).window = {
      api: { stats: { get: (q: any) => getStats(q), getCode: async (q: any) => getCodeStats(q) } }
    }
    __resetCaches()
    const appItems = await loadAppItemUsage()
    const codeItems = await loadCodeItemUsage()
    leaderboard.push({
      state: st.name,
      codingRows,
      appRows,
      appItemUsage: Array.from(appItems.entries()),
      codeItemUsage: Object.fromEntries(codeItems),
      itemUsage: {
        code: Object.fromEntries(codeItems),
        devtools: Object.fromEntries(Array.from(appItems, ([item, u]) => [item.toLowerCase(), u.ms]))
      }
    })
  }
  // empty bundles push nothing
  G.upserts = []
  await pushLeaderboard('user-1', { codingSessions: [{ language: 'Other', durationMs: 5, startedAt: 0 }], appUsageSessions: [] } as any)
  await pushAppLeaderboard('user-1', { codingSessions: [], appUsageSessions: [{ appName: 'Finder', durationMs: 5, startedAt: 0 }] } as any)
  const emptyPushes = G.upserts.length

  // direct interval-detail cases around DST and midnight
  const intervalCases: any[] = []
  const handmade = [
    { startedAt: L(2026, 2, 7, 22, 0), endedAt: L(2026, 2, 8, 4, 0) },
    { startedAt: L(2026, 2, 8, 1, 30), endedAt: L(2026, 2, 8, 3, 30) },
    { startedAt: L(2026, 10, 1, 0, 45), endedAt: L(2026, 10, 1, 2, 15) },
    { startedAt: L(2026, 10, 1, 23, 0), endedAt: L(2026, 10, 2, 1, 0) },
    { startedAt: L(2026, 9, 31, 23, 30), endedAt: L(2026, 10, 1, 0, 30) },
    { startedAt: L(2025, 11, 31, 23, 0), endedAt: L(2026, 0, 1, 2, 0) },
    { startedAt: L(2026, 1, 28, 12, 0), endedAt: L(2026, 1, 28, 11, 0) },
    { startedAt: L(2024, 1, 29, 10, 0), endedAt: L(2024, 1, 29, 12, 0) }
  ]
  for (const now of [L(2026, 2, 8, 12, 0), L(2026, 10, 1, 18, 30), L(2026, 10, 2, 0, 15), L(2026, 0, 1, 1, 0), L(2026, 2, 9, 0, 0, 0, 1)]) {
    G.now = now
    for (const range of ['today', 'week', 'month', 'year', 'all']) {
      intervalCases.push({ now, range, intervals: handmade, out: buildIntervalDetail(handmade, range as any) })
    }
  }

  write(tzTag, 'stats', {
    tz,
    dataset,
    states,
    stats,
    todo,
    code,
    details,
    home,
    leaderboard,
    emptyPushes,
    intervalCases
  })
}

// ---- calendar recurrence ---------------------------------------------------------------

function recurrenceEvents(): any[] {
  const events: any[] = []
  let n = 0
  const add = (startMs: number, durationMs: number, recurrence: any): void => {
    n++
    events.push({ id: `e${n}`, startMs, endMs: startMs + durationMs, recurrence })
  }
  const R = (freq: string, extra: any = {}): any => ({ freq, interval: 1, daysOfWeek: [], count: 0, untilMs: null, ...extra })
  add(L(2026, 2, 5, 9, 0), HOUR, null)
  add(L(2026, 2, 8, 2, 30), 30 * MIN, null)
  add(L(2026, 1, 1, 9, 0), HOUR, R('daily'))
  add(L(2026, 1, 1, 2, 30), HOUR, R('daily'))
  add(L(2026, 9, 1, 1, 30), HOUR, R('daily', { interval: 2 }))
  add(L(2026, 0, 31, 23, 0), 2 * HOUR, R('daily', { interval: 3, count: 40 }))
  add(L(2026, 2, 1, 0, 0), DAY, R('daily', { untilMs: L(2026, 2, 20) }))
  add(L(2026, 0, 7, 9, 0), HOUR, R('weekly'))
  add(L(2026, 0, 7, 9, 0), HOUR, R('weekly', { daysOfWeek: [1, 3, 5] }))
  add(L(2026, 0, 7, 9, 0), HOUR, R('weekly', { daysOfWeek: [0, 6] }))
  add(L(2026, 0, 7, 18, 45), 45 * MIN, R('weekly', { daysOfWeek: [5, 1, 1, 9, -1], interval: 2 }))
  add(L(2026, 1, 25, 2, 30), HOUR, R('weekly', { daysOfWeek: [0] }))
  add(L(2026, 9, 25, 1, 30), HOUR, R('weekly', { daysOfWeek: [0], count: 6 }))
  add(L(2026, 0, 7, 9, 0), HOUR, R('weekly', { daysOfWeek: [2, 4], untilMs: L(2026, 2, 12, 9, 0) }))
  add(L(2026, 0, 7, 9, 0), HOUR, R('weekly', { interval: 0, count: -3 }))
  add(L(2025, 11, 31, 22, 0), 3 * HOUR, R('weekly', { interval: 3, daysOfWeek: [3, 4] }))
  add(L(2026, 0, 31, 10, 0), HOUR, R('monthly'))
  add(L(2026, 0, 30, 10, 0), HOUR, R('monthly'))
  add(L(2026, 0, 29, 10, 0), HOUR, R('monthly', { count: 14 }))
  add(L(2026, 0, 15, 2, 30), HOUR, R('monthly'))
  add(L(2026, 0, 31, 10, 0), HOUR, R('monthly', { interval: 2 }))
  add(L(2025, 10, 30, 23, 30), 2 * HOUR, R('monthly', { interval: 3, untilMs: L(2027, 0, 1) }))
  add(L(2024, 1, 29, 8, 0), HOUR, R('yearly'))
  add(L(2024, 1, 29, 8, 0), HOUR, R('yearly', { interval: 2 }))
  add(L(2024, 1, 28, 8, 0), HOUR, R('yearly', { count: 4 }))
  add(L(2026, 2, 8, 2, 30), HOUR, R('yearly'))
  add(L(2026, 10, 1, 1, 30), HOUR, R('yearly', { untilMs: L(2030, 0, 1) }))
  add(L(2026, 1, 10, 0, 0), 3 * DAY, R('weekly'))
  add(L(2026, 2, 7, 0, 0), 2 * DAY, null)
  add(L(2026, 2, 1, 9, 0), 0, R('daily', { count: 3 }))
  add(L(2026, 2, 1, 9, 0), HOUR, R('daily', { untilMs: L(2026, 2, 1, 9, 0) }))
  add(L(2026, 2, 1, 9, 0), HOUR, R('daily', { untilMs: L(2026, 2, 1, 8, 59) }))
  add(L(2026, 2, 1, 9, 0), HOUR, R('daily', { count: 1 }))
  add(L(2000, 0, 1, 7, 0), HOUR, R('daily'))
  add(L(2026, 4, 31, 12, 0), HOUR, R('monthly', { count: 3, untilMs: L(2026, 5, 1) }))
  add(L(2026, 2, 8, 12, 0), -HOUR, R('daily'))
  return events
}

function writeRecurrence(): void {
  const events = recurrenceEvents()
  const windows = [
    [L(2026, 0, 1), L(2026, 1, 1)],
    [L(2026, 1, 22), L(2026, 2, 15)],
    [L(2026, 9, 25), L(2026, 10, 8)],
    [L(2027, 1, 1), L(2027, 2, 1)],
    [L(2028, 1, 1), L(2028, 2, 5)],
    [L(2020, 0, 1), L(2020, 0, 8)],
    [L(2026, 2, 8), L(2026, 2, 9)],
    [L(2054, 0, 1), L(2054, 0, 10)]
  ]
  const expand: any[] = []
  const next: any[] = []
  for (const e of events) {
    for (const [ws, we] of windows) expand.push({ event: e.id, ws, we, out: expandOccurrences(e, ws, we) })
    for (const from of [e.startMs - 1, e.startMs, e.startMs + 1, L(2026, 2, 8, 3, 0), L(2026, 10, 1, 1, 45), L(2027, 5, 1), L(2060, 0, 1)]) {
      next.push({ event: e.id, from, out: nextOccurrenceAfter(e, from) })
    }
  }
  const rules = events.map((e) => e.recurrence)
  rules.push({ freq: 'weekly', interval: 1, daysOfWeek: [], count: 0, untilMs: Date.UTC(2026, 11, 31, 23, 59, 59, 999) })
  rules.push({ freq: 'daily', interval: 4, daysOfWeek: [1], count: 0, untilMs: L(2026, 0, 1) })
  const rrule = rules.map((r) => ({ recurrence: r, out: toRRuleLines(r) }))
  const describe = rules.map((r) => ({ recurrence: r, out: describeCalendarRecurrence(r) }))
  write(tzTag, 'recurrence', { tz, events, expand, next, rrule, describe })
}

// ---- watchers ----------------------------------------------------------------------------

function baseTask(id: string, extra: any): any {
  return {
    id, categoryId: 'c1', parentTaskId: null, name: `Task ${id}`, description: '', images: [], priority: 'medium',
    status: 'todo', statusChangedAt: null, deadline: null, estimatedMs: null, accumulatedMs: 0, runningSince: null,
    deadlineNotifiedAt: null, sprintNumber: null, linkedTimerId: null, timerTargetMs: null, recurrence: null,
    completionCount: 0, lastCompletedAt: null, nextDueAt: null, order: 0, createdAt: 0, updatedAt: 0, ...extra
  }
}

async function runChecks(nows: number[], fn: () => void, snapshot: () => any): Promise<any[]> {
  const out: any[] = []
  for (const now of nows) {
    G.now = now
    const before = snapshot()
    G.log = []
    G.logging = true
    fn()
    G.logging = false
    out.push({ now, before, actions: G.log, after: snapshot() })
  }
  return out
}

async function writeWatchers(): Promise<void> {
  resetStores()
  // --- clock
  const day = L(2026, 2, 8) // NY spring-forward day (a Sunday)
  const fall = L(2026, 10, 1) // NY fall-back day (a Sunday)
  const alarm = (id: string, hour: number, minute: number, extra: any = {}): any => ({
    id, name: `Alarm ${id}`, hour, minute, repeat: 'once', daysOfWeek: [], enabled: true, lastTriggeredAt: null,
    createdAt: 0, updatedAt: 0, ...extra
  })
  setFile('alarms.json', [
    alarm('a1', 7, 0),
    alarm('a2', 7, 0, { repeat: 'weekly', daysOfWeek: [0, 6] }),
    alarm('a3', 7, 0, { repeat: 'weekly', daysOfWeek: [1, 2, 3, 4, 5] }),
    alarm('a4', 7, 1, { enabled: false }),
    alarm('a5', 2, 30, { repeat: 'weekly' }),
    alarm('a6', 1, 30, { repeat: 'weekly' }),
    alarm('a7', 7, 0, { lastTriggeredAt: day + 7 * HOUR - 30_000 }),
    alarm('a8', 23, 59, { repeat: 'weekly', daysOfWeek: [0] })
  ])
  const cd = (id: string, status: string, endsAt: number | null, extra: any = {}): any => ({
    id, name: `Countdown ${id}`, durationMs: 60_000, remainingMs: 60_000, status, endsAt, createdAt: 0, updatedAt: 0, ...extra
  })
  setFile('countdown-timers.json', [
    cd('c1', 'running', day + 7 * HOUR + 15_000),
    cd('c2', 'running', day + 7 * HOUR + 15_000),
    cd('c3', 'paused', day + 7 * HOUR, { remainingMs: 5000 }),
    cd('c4', 'running', null),
    cd('c5', 'running', day + 8 * HOUR),
    cd('c6', 'idle', day)
  ])
  const clockNows: number[] = []
  for (let t = day + 6 * HOUR + 59 * MIN; t <= day + 7 * HOUR + 2 * MIN; t += 10_000) clockNows.push(t)
  clockNows.push(day + 8 * HOUR, day + 1 * HOUR + 30 * MIN, day + 3 * HOUR + 30 * MIN, day + 23 * HOUR + 59 * MIN + 5000)
  for (let t = fall + 1 * HOUR + 29 * MIN; t <= fall + 3 * HOUR; t += 30 * MIN) clockNows.push(t)
  clockNows.push(fall + 1 * HOUR + 30 * MIN + 1000, fall + 2 * HOUR + 30 * MIN + 2000)
  const clock = await runChecks(clockNows, checkClock, () => ({ alarms: listAlarms(), countdownTimers: listCountdownTimers() }))

  // --- deadlines
  const base = L(2026, 5, 10, 12, 0)
  setFile('tasks.json', [
    baseTask('d1', { deadline: base - HOUR }),
    baseTask('d2', { deadline: base + 23 * HOUR }),
    baseTask('d3', { deadline: base + 24 * HOUR }),
    baseTask('d4', { deadline: base + 24 * HOUR + 1 }),
    baseTask('d5', { deadline: base + 3 * DAY }),
    baseTask('d6', { deadline: base - DAY, status: 'finished' }),
    baseTask('d7', { deadline: base - DAY, deadlineNotifiedAt: base - 2 * DAY }),
    baseTask('d8', { deadline: null }),
    baseTask('d9', { deadline: base, status: 'in_progress' })
  ])
  const deadlines = await runChecks([base, base + MIN, base + 2 * DAY, base + 5 * DAY], checkDeadlines, () => ({ tasks: listTasks() }))

  // --- recurring
  const rec = { mode: 'daily', calendarMode: 'week', daysOfWeek: [], daysOfMonth: [] }
  setFile('tasks.json', [
    baseTask('r1', { recurrence: rec, status: 'finished', nextDueAt: base }),
    baseTask('r2', { recurrence: rec, status: 'finished', nextDueAt: base + HOUR }),
    baseTask('r3', { recurrence: rec, status: 'todo', nextDueAt: base - HOUR }),
    baseTask('r4', { recurrence: null, status: 'finished', nextDueAt: base - HOUR }),
    baseTask('r5', { recurrence: rec, status: 'finished', nextDueAt: null }),
    baseTask('r6', { recurrence: { ...rec, mode: 'weekly', daysOfWeek: [1] }, status: 'finished', nextDueAt: base - DAY })
  ])
  const recurring = await runChecks([base - MIN, base, base + HOUR, base + 2 * HOUR], checkRecurring, () => ({ tasks: listTasks() }))

  // --- timer-linked tasks
  setFile('timers.json', [
    { id: 'tm1', name: 'T1', description: '', imagePath: null, createdAt: 0, updatedAt: 0, accumulatedMs: 50 * MIN, runningSince: base - 5 * MIN, lastResetAt: null },
    { id: 'tm2', name: 'T2', description: '', imagePath: null, createdAt: 0, updatedAt: 0, accumulatedMs: 0, runningSince: null, lastResetAt: null },
    { id: 'tm3', name: 'T3', description: '', imagePath: null, createdAt: 0, updatedAt: 0, accumulatedMs: 10, runningSince: base + HOUR, lastResetAt: null }
  ])
  setFile('tasks.json', [
    baseTask('l1', { linkedTimerId: 'tm1', timerTargetMs: HOUR }),
    baseTask('l2', { linkedTimerId: 'tm1', timerTargetMs: 56 * MIN }),
    baseTask('l3', { linkedTimerId: 'tm1', timerTargetMs: HOUR, status: 'finished' }),
    baseTask('l4', { linkedTimerId: 'tm2', timerTargetMs: 0 }),
    baseTask('l5', { linkedTimerId: 'tm1', timerTargetMs: null }),
    baseTask('l6', { linkedTimerId: 'tm1', timerTargetMs: 2 * HOUR, recurrence: rec })
  ])
  const timerTasks = await runChecks(
    [base, base + 15_000, base + 6 * MIN, base + 10 * MIN, base + 2 * HOUR],
    checkRunningTimers,
    () => ({ timers: listTimers(), tasks: listTasks() })
  )

  // --- calendar reminders
  const ev = (id: string, startMs: number, extra: any = {}): any => ({
    id, calendarId: 'local-default', source: 'local', googleEventId: null, recurringEventId: null, title: `Event ${id}`,
    description: '', location: '', allDay: false, startMs, endMs: startMs + HOUR, recurrence: null, reminderMinutes: [10],
    color: null, taskIds: [], pendingSync: false, googleUpdatedAt: null, firedReminders: [], createdAt: 0, updatedAt: 0, ...extra
  })
  const cday = L(2026, 2, 8)
  setFile('calendars.json', [
    { id: 'local-default', googleId: null, name: 'My Calendar', color: 'indigo', visible: true, readOnly: false, primary: false, source: 'local', order: 0, createdAt: 0, updatedAt: 0 },
    { id: 'hidden', googleId: null, name: 'Hidden', color: 'red', visible: false, readOnly: false, primary: false, source: 'local', order: 1, createdAt: 0, updatedAt: 0 }
  ])
  setFile('calendar-events.json', [
    ev('v1', cday + 9 * HOUR, { location: 'Room 4' }),
    ev('v2', cday + 9 * HOUR, { reminderMinutes: [0, 5, 60, 90, 1440] }),
    ev('v3', cday + 9 * HOUR, { calendarId: 'hidden' }),
    ev('v4', cday + 9 * HOUR, { calendarId: 'missing-calendar' }),
    ev('v5', cday + 9 * HOUR, { reminderMinutes: [] }),
    ev('v6', cday - 7 * DAY + 9 * HOUR, { recurrence: { freq: 'daily', interval: 1, daysOfWeek: [], count: 0, untilMs: null } }),
    ev('v7', cday, { allDay: true, endMs: cday + DAY, reminderMinutes: [30] }),
    ev('v8', cday + 9 * HOUR, { reminderMinutes: [10, 10] }),
    ev('v9', cday + 9 * HOUR, { firedReminders: [`${cday + 9 * HOUR}:10`] }),
    ev('v10', cday + 3 * HOUR + 30 * MIN, { reminderMinutes: [60, 61] }),
    ev('v11', cday + 13 * HOUR + 5 * MIN, { reminderMinutes: [125, 0], location: 'Online' })
  ])
  const calNows: number[] = []
  for (let t = cday + 8 * HOUR + 45 * MIN; t <= cday + 9 * HOUR + 10 * MIN; t += 20_000) calNows.push(t)
  calNows.push(cday - 23 * HOUR - 30 * MIN, cday - 23 * HOUR - 10 * MIN, cday + 2 * HOUR + 31 * MIN, cday + 3 * HOUR + 1000)
  calNows.push(cday + 11 * HOUR, cday + 13 * HOUR + 5 * MIN, cday + 30 * DAY)
  calNows.sort((a, b) => a - b)
  const calendar = await runChecks(calNows, checkReminders, () => ({ calendars: listCalendars(), events: listEvents() }))

  const leads = [-5, 0, 1, 59, 60, 61, 90, 120, 125, 1440].map((m) => ({ minutes: m, out: describeLead(m) }))
  const eventTimes = [cday, cday + 9 * HOUR + 5 * MIN, cday + 12 * HOUR, cday + 12 * HOUR + 30 * MIN, cday + 23 * HOUR + 59 * MIN].flatMap((t) =>
    [false, true].map((allDay) => ({ t, allDay, out: formatEventTime(t, allDay) }))
  )

  write(tzTag, 'watchers', { tz, clock, deadlines, recurring, timerTasks, calendar, leads, eventTimes })
}

// ---- trackers ------------------------------------------------------------------------------

async function writeTrackers(): Promise<void> {
  resetStores()
  // app tracker: a long sequence of polls 5 s apart with app switches, idle gaps
  // (no active app), long stretches (checkpoints) and a stop.
  const t0 = L(2026, 2, 7, 23, 50)
  const apps: ({ name: string; path: string | null } | null)[] = [
    { name: 'Code', path: '/Applications/Visual Studio Code.app' },
    { name: 'Google Chrome', path: '/Applications/Google Chrome.app' },
    { name: 'Code', path: '/Applications/Other Code.app' },
    { name: 'Finder', path: null },
    null
  ]
  const appSteps: any[] = []
  let t = t0
  let active = apps[0]
  for (let i = 0; i < 400; i++) {
    if (rnd() < 0.08) active = pick(apps)
    t += rnd() < 0.03 ? randInt(10_000, 200_000) : rnd() < 0.05 ? randInt(0, 1500) : 5000
    appSteps.push({ type: 'poll', active, now: t })
  }
  appSteps.push({ type: 'stop', now: t + 777 })
  appSteps.push({ type: 'poll', active: apps[1], now: t + 1000 })
  appSteps.push({ type: 'poll', active: apps[1], now: t + 61_000 })
  appSteps.push({ type: 'poll', active: apps[1], now: t + 61_500 })
  appSteps.push({ type: 'stop', now: t + 62_000 })
  appSteps.push({ type: 'stop', now: t + 70_000 })
  const appTrace: any[] = []
  G.uuid = 0
  for (const step of appSteps) {
    G.log = []
    G.now = step.now
    if (step.type === 'poll') {
      G.activeApp = () => step.active
      await appTracker.poll()
    } else {
      appTracker.stopAppTracker()
    }
    appTrace.push({ ...step, sessions: G.log.map((l) => l.session), current: appTracker.currentAppUsage() })
  }

  // code tracker
  const files = [
    { filePath: '/w/a.ts', fileName: 'a.ts', projectName: 'P', language: 'typescript' },
    { filePath: '/w/b.luau', fileName: 'b.luau', projectName: 'Game', language: 'plaintext' },
    { filePath: '/w/Dockerfile', fileName: 'Dockerfile', projectName: null, language: 'dockerfile' },
    { filePath: '/w/c.xyz', fileName: 'c.xyz', projectName: '', language: 'mylang' },
    { filePath: '/w/a.ts', fileName: 'a-renamed.ts', projectName: 'P2', language: 'typescript' }
  ]
  const codeSteps: any[] = []
  let ct = L(2026, 10, 1, 0, 40)
  let file = files[0]
  for (let i = 0; i < 450; i++) {
    const r = rnd()
    if (r < 0.1) file = pick(files)
    const gapKind = rnd()
    ct += gapKind < 0.7 ? randInt(1000, 30_000) : gapKind < 0.85 ? randInt(30_000, 120_000) : gapKind < 0.95 ? randInt(120_000, 400_000) : randInt(0, 10)
    const kind = rnd()
    if (kind < 0.85) codeSteps.push({ type: 'heartbeat', payload: file, now: ct })
    else if (kind < 0.95) codeSteps.push({ type: 'sweep', now: ct })
    else if (kind < 0.98) codeSteps.push({ type: 'last24h', now: ct })
    else codeSteps.push({ type: 'stop', now: ct })
    if (i === 200) codeSteps.push({ type: 'reset' })
  }
  codeSteps.push({ type: 'last24h', now: ct + 1000 })
  codeSteps.push({ type: 'stop', now: ct + 10 * MIN })
  const codeTrace: any[] = []
  G.uuid = 0
  setFile('coding-sessions.json', [])
  for (const step of codeSteps) {
    G.log = []
    if (step.now !== undefined) G.now = step.now
    let value: number | null = null
    if (step.type === 'heartbeat') codeTracker.handleHeartbeat({ ...step.payload })
    else if (step.type === 'sweep') codeTracker.sweepIdle()
    else if (step.type === 'stop') codeTracker.stopCodeTracker()
    else if (step.type === 'reset') codeTracker.resetCodeTracking()
    else if (step.type === 'last24h') value = codeTracker.getLast24hCodingMs()
    codeTrace.push({
      ...step,
      sessions: G.log.map((l) => l.session),
      current: codeTracker.currentCodingSession(),
      status: codeTracker.getCodeTrackerStatus(51820),
      value
    })
  }
  write(tzTag, 'trackers', { tz, appTrace, codeTrace })
}

// ---- calendar grid ---------------------------------------------------------------------------

function writeGrid(): void {
  G.now = L(2026, 2, 8, 10, 0)
  const anchors = [
    L(2026, 2, 8, 10, 0), L(2026, 2, 8, 3, 30), L(2026, 10, 1, 1, 30), L(2026, 0, 31, 15, 45, 30, 500),
    L(2024, 1, 29, 12, 0), L(2026, 11, 31, 23, 59, 59, 999), L(2026, 4, 31, 0, 0), L(2027, 0, 1), L(2026, 6, 15, 9, 9, 9, 9)
  ]
  const views = ['month', 'week', 'day', 'agenda']
  const arithmetic = anchors.map((a) => ({
    anchor: a,
    startOfDay: grid.startOfDay(a),
    addDays: [-400, -31, -1, 0, 1, 7, 30, 365].map((d) => [d, grid.addDays(a, d)]),
    addMonths: [-13, -1, 1, 2, 12, 25].map((m) => [m, grid.addMonths(a, m)]),
    startOfWeek: grid.startOfWeek(a),
    startOfMonth: grid.startOfMonth(a),
    atHour: [0, 2, 3, 9, 23, 24].map((h) => [h, grid.atHour(grid.startOfDay(a), h)]),
    monthGridStart: grid.monthGridStart(a),
    isToday: grid.isToday(a),
    windows: views.map((v) => [v, grid.viewWindow(v as any, a)]),
    steps: views.flatMap((v) => [-1, 1].map((d) => [v, d, grid.stepAnchor(v as any, a, d as -1 | 1)])),
    snap: [15, 30, 60].map((s) => [s, grid.snapToSlot(a + 7 * MIN + 30_000, s)])
  }))

  const calendars = [
    { id: 'local-default', googleId: null, name: 'Mine', color: 'teal', visible: true, readOnly: false, primary: false, source: 'local', order: 0, createdAt: 0, updatedAt: 0 },
    { id: 'g1', googleId: 'x@y', name: 'Google', color: 'red', visible: true, readOnly: true, primary: true, source: 'google', order: 1, createdAt: 0, updatedAt: 0 },
    { id: 'hidden', googleId: null, name: 'Hidden', color: 'pink', visible: false, readOnly: false, primary: false, source: 'local', order: 2, createdAt: 0, updatedAt: 0 }
  ]
  const d0 = L(2026, 2, 8)
  const ev = (id: string, startMs: number, endMs: number, extra: any = {}): any => ({
    id, calendarId: 'local-default', source: 'local', googleEventId: null, recurringEventId: null, title: `Event ${id}`,
    description: '', location: '', allDay: false, startMs, endMs, recurrence: null, reminderMinutes: [], color: null,
    taskIds: [], pendingSync: false, googleUpdatedAt: null, firedReminders: [], createdAt: 0, updatedAt: 0, ...extra
  })
  const events = [
    ev('a', d0 + 9 * HOUR, d0 + 10 * HOUR, { title: 'alpha' }),
    ev('b', d0 + 9 * HOUR, d0 + 11 * HOUR, { title: 'Beta', color: 'violet' }),
    ev('c', d0 + 9 * HOUR + 30 * MIN, d0 + 9 * HOUR + 45 * MIN, { title: 'gamma', calendarId: 'g1', source: 'google', recurringEventId: 'series' }),
    ev('d', d0 + 10 * HOUR, d0 + 12 * HOUR, { title: 'Alpha' }),
    ev('e', d0 + 13 * HOUR, d0 + 13 * HOUR + 5 * MIN, { title: 'short', pendingSync: true, location: 'Here' }),
    ev('f', d0 + 13 * HOUR, d0 + 13 * HOUR, { title: 'zero' }),
    ev('g', d0, d0 + DAY, { allDay: true, title: 'all day' }),
    ev('h', d0 - DAY + 20 * HOUR, d0 + DAY + 2 * HOUR, { title: 'multi' }),
    ev('i', d0 + 23 * HOUR + 30 * MIN, d0 + DAY + HOUR, { title: 'late' }),
    ev('j', d0 + 9 * HOUR, d0 + 10 * HOUR, { calendarId: 'hidden' }),
    ev('k', d0 + 9 * HOUR, d0 + 10 * HOUR, { calendarId: 'gone' }),
    ev('l', d0 - 6 * DAY + 8 * HOUR, d0 - 6 * DAY + 9 * HOUR, { title: 'daily', recurrence: { freq: 'daily', interval: 1, daysOfWeek: [], count: 0, untilMs: null } }),
    ev('m', d0 + 1 * HOUR, d0 + 4 * HOUR, { title: 'a b' }),
    ev('n', d0 + 1 * HOUR, d0 + 2 * HOUR, { title: 'a-b' }),
    ev('o', d0 + 1 * HOUR, d0 + 3 * HOUR, { title: 'ab' }),
    ev('p', d0 + 2 * HOUR + 30 * MIN, d0 + 5 * HOUR, { title: 'AB', color: '' }),
    ev('q', d0 + 15 * HOUR, d0 + 16 * HOUR, { title: 'Z1' }),
    ev('r', d0 + 15 * HOUR, d0 + 16 * HOUR, { title: 'z1' }),
    ev('s', d0 + 15 * HOUR + 30 * MIN, d0 + 17 * HOUR, { title: '10 o clock' }),
    ev('t', d0 + 16 * HOUR, d0 + 18 * HOUR, { title: '(paren)' })
  ]
  const alarms = [
    { id: 'al1', name: 'Wake', hour: 7, minute: 0, repeat: 'weekly', daysOfWeek: [], enabled: true, lastTriggeredAt: null, createdAt: 0, updatedAt: 0 },
    { id: 'al2', name: 'Once past', hour: 8, minute: 0, repeat: 'once', daysOfWeek: [], enabled: true, lastTriggeredAt: null, createdAt: 0, updatedAt: 0 },
    { id: 'al3', name: 'Once future', hour: 11, minute: 0, repeat: 'once', daysOfWeek: [], enabled: true, lastTriggeredAt: null, createdAt: 0, updatedAt: 0 },
    { id: 'al4', name: 'Weekdays', hour: 2, minute: 30, repeat: 'weekly', daysOfWeek: [0, 1, 2], enabled: true, lastTriggeredAt: null, createdAt: 0, updatedAt: 0 },
    { id: 'al5', name: 'Off', hour: 9, minute: 0, repeat: 'weekly', daysOfWeek: [], enabled: false, lastTriggeredAt: null, createdAt: 0, updatedAt: 0 }
  ]
  const tasks = [
    baseTask('g1', { deadline: d0 + 9 * HOUR, priority: 'urgent' }),
    baseTask('g2', { deadline: d0 + 9 * HOUR, priority: 'low', status: 'finished', recurrence: { mode: 'daily', calendarMode: 'week', daysOfWeek: [], daysOfMonth: [] } }),
    baseTask('g3', { deadline: d0 + 23 * HOUR + 50 * MIN, priority: 'high' }),
    baseTask('g4', { deadline: null }),
    baseTask('g5', { deadline: d0 + 40 * DAY })
  ]
  const windows = views.map((v) => grid.viewWindow(v as any, d0 + 10 * HOUR))
  windows.push(grid.viewWindow('week', L(2026, 10, 1, 12, 0)))
  const builds = windows.map((w) => ({
    window: w,
    events: grid.buildEventItems(events, calendars, w.startMs, w.endMs),
    alarms: grid.buildAlarmItems(alarms, w.startMs, w.endMs),
    tasks: grid.buildTaskItems(tasks, w.startMs, w.endMs)
  }))
  const weekWindow = windows[1]
  const allItems = [...builds[1].events, ...builds[1].alarms, ...builds[1].tasks]
  const days: any[] = []
  for (let dayStart = weekWindow.startMs; dayStart < weekWindow.endMs; dayStart = grid.addDays(dayStart, 1)) {
    days.push({
      dayStart,
      onDay: grid.itemsOnDay(allItems, dayStart).map((i) => i.key),
      allDay: grid.allDayItems(allItems, dayStart).map((i) => i.key),
      layout: grid.layoutDayItems(grid.itemsOnDay(allItems, dayStart), dayStart).map((p) => ({
        key: p.item.key, topPct: p.topPct, heightPct: p.heightPct, column: p.column, columns: p.columns
      }))
    })
  }
  write(tzTag, 'grid', { tz, now: G.now, arithmetic, calendars, events, alarms, tasks, builds, allItems, days })
}

// ===================================================================================

async function main(): Promise<void> {
  if (commonFlag === 'common') await writeCommon()
  rnd = mulberry32(777)
  const ds = buildDataset()
  await writeStats(ds)
  writeRecurrence()
  await writeWatchers()
  await writeTrackers()
  writeGrid()
  console.log(`[golden] ${tz}: done`)
}

main().catch((error) => {
  console.error(error)
  process.exit(1)
})
