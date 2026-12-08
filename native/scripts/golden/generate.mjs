#!/usr/bin/env node
// Golden fixture generator (temporary: deleted at cutover with the Electron app).
//
// Bundles the real TypeScript functions from src/ with the repo's esbuild,
// replacing electron, the JSON file layer, process spawning and a few module
// singletons with in-memory stubs (stubs/*.ts), then runs the harness once per
// time zone and writes the expected outputs to native/tests/golden/fixtures/.
//
//   node native/scripts/golden/generate.mjs
//
// Deterministic: Date.now() and new Date() are pinned per case, randomUUID is a
// counter and every dataset comes from a seeded PRNG.
import { execFileSync } from 'node:child_process'
import { mkdirSync, rmSync, readFileSync, existsSync } from 'node:fs'
import { tmpdir } from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const here = path.dirname(fileURLToPath(import.meta.url))
const repo = path.resolve(here, '../../..')
const src = path.join(repo, 'src')
const outDir = path.join(repo, 'native/tests/golden/fixtures')
const esbuild = (await import(path.join(repo, 'node_modules/esbuild/lib/main.js'))).default

const stub = (name) => path.join(here, 'stubs', name)
const noExt = (p) => p.replace(/\.(ts|tsx|js|mjs)$/, '')

// Imports replaced everywhere.
const bareStubs = {
  electron: stub('electron.ts'),
  '@electron-toolkit/utils': stub('electronToolkit.ts'),
  crypto: stub('crypto.ts'),
  child_process: stub('childProcess.ts'),
  process: stub('process.ts'),
  react: stub('react.ts')
}

// Source files replaced everywhere (absolute path without extension -> stub).
const fileStubs = {
  [path.join(src, 'main/store/jsonFile')]: stub('jsonFile.ts'),
  [path.join(src, 'main/store/paths')]: stub('paths.ts'),
  [path.join(src, 'main/store/identity')]: stub('identity.ts'),
  [path.join(src, 'main/broadcast')]: stub('broadcast.ts'),
  [path.join(src, 'main/googleCalendar')]: stub('googleCalendar.ts'),
  [path.join(src, 'main/calendarWindow')]: stub('calendarWindow.ts'),
  [path.join(src, 'renderer/src/supabase/client')]: stub('supabase.ts')
}

// Source files replaced only for some importers: stats and the watchers see
// spies/fakes, while the harness imports the real modules directly.
const importerStubs = [
  { target: 'main/appCategory', importers: ['main/stats'], stub: stub('appCategoryFake.ts') },
  { target: 'main/appTracker', importers: ['main/stats', 'main/homeSummary', 'main/appDetailStats'], stub: stub('liveApp.ts') },
  { target: 'main/codeTracker', importers: ['main/stats'], stub: stub('liveCoding.ts') },
  { target: 'main/store/clock', importers: ['main/clockWatcher'], stub: stub('spyClock.ts') },
  { target: 'main/store/todo', importers: ['main/deadlineNotifier', 'main/recurringTaskWatcher', 'main/timerTaskWatcher'], stub: stub('spyTodo.ts') },
  { target: 'main/store/calendar', importers: ['main/calendarWatcher'], stub: stub('spyCalendar.ts') },
  { target: 'main/store/appUsage', importers: ['main/appTracker'], stub: stub('spyAppUsage.ts') },
  { target: 'main/store/codeSessions', importers: ['main/codeTracker'], stub: stub('spyCodeSessions.ts') },
  {
    target: 'main/store/achievements',
    importers: ['main/store/todo', 'main/store/appUsage', 'main/store/codeSessions', 'main/store/timers'],
    stub: stub('achievementsNoop.ts')
  }
]

// Internal functions the harness needs, exported by appending to the module, and
// textual hooks where a module reads the OS.
const transforms = {
  // intervalDetail.ts splitByDay never terminates for an interval inside the last
  // hour of a 25-hour (DST fall-back) day: dayStart + DAY_MS lands on 23:00 of the
  // same day, so the slice is empty and the cursor stops moving. The C++ port
  // guards that case by moving to the next local midnight; the same guard is
  // applied here so the generator finishes. It only ever runs where the original
  // would have hung, so every other output is unchanged.
  'main/intervalDetail': (s) => {
    const from = '    const sliceEnd = Math.min(endedAt, dayStart + DAY_MS)\n    slices.push'
    if (!s.includes(from)) throw new Error('intervalDetail guard not applied')
    return s.replace(
      from,
      '    let sliceEnd = Math.min(endedAt, dayStart + DAY_MS)\n' +
        '    if (sliceEnd <= cursor) {\n' +
        '      const d = new Date(dayStart)\n' +
        '      sliceEnd = Math.min(endedAt, new Date(d.getFullYear(), d.getMonth(), d.getDate() + 1).getTime())\n' +
        '    }\n    slices.push'
    )
  },
  'main/clockWatcher': (s) => s + '\nexport { checkClock }\n',
  'main/deadlineNotifier': (s) => s + '\nexport { checkDeadlines }\n',
  'main/recurringTaskWatcher': (s) => s + '\nexport { checkRecurring }\n',
  'main/timerTaskWatcher': (s) => s + '\nexport { checkRunningTimers }\n',
  'main/calendarWatcher': (s) => s + '\nexport { checkReminders, describeLead, formatEventTime }\n',
  'main/appCategory': (s) => s + '\nexport { formatCategory }\n',
  'main/appTracker': (s) => {
    const hooked = s.replace('const active = await getActiveApp()', 'const active = await globalThis.__golden.activeApp()')
    if (hooked === s) throw new Error('appTracker hook not applied')
    return hooked + '\nexport { poll }\n'
  },
  'main/codeTracker': (s) => s + '\nexport { handleHeartbeat, sweepIdle, getLast24hCodingMs, handleRequest }\n',
  'renderer/src/leaderboard/leaderboardUsage': (s) =>
    s + '\nexport { loadCodeItemUsage }\nexport function __resetCaches() { appsCache = null; codeCache = null }\n'
}

const resolveTs = (base) => {
  for (const ext of ['.ts', '.tsx', '/index.ts']) if (existsSync(base + ext)) return base + ext
  return null
}

const goldenPlugin = {
  name: 'golden-stubs',
  setup(build) {
    build.onResolve({ filter: /.*/ }, (args) => {
      if (bareStubs[args.path]) return { path: bareStubs[args.path] }
      let abs = null
      if (args.path.startsWith('@shared/')) abs = path.join(src, 'shared', args.path.slice('@shared/'.length))
      else if (args.path.startsWith('.')) abs = path.resolve(args.resolveDir, args.path)
      if (!abs) return undefined
      abs = noExt(abs)
      if (fileStubs[abs]) return { path: fileStubs[abs] }
      const importer = noExt(args.importer)
      for (const rule of importerStubs) {
        if (abs === path.join(src, rule.target) && rule.importers.some((i) => importer === path.join(src, i))) {
          return { path: rule.stub }
        }
      }
      if (abs.startsWith(src)) {
        const resolved = resolveTs(abs)
        if (resolved) return { path: resolved }
      }
      return undefined
    })
    build.onLoad({ filter: /\.(ts|tsx)$/ }, (args) => {
      const rel = noExt(path.relative(src, args.path))
      const transform = transforms[rel]
      if (!transform) return undefined
      return { contents: transform(readFileSync(args.path, 'utf8')), loader: 'ts' }
    })
  }
}

const bundle = path.join(tmpdir(), `shiba-golden-${process.pid}.cjs`)
await esbuild.build({
  entryPoints: [path.join(here, 'harness.ts')],
  bundle: true,
  platform: 'node',
  format: 'cjs',
  target: 'node20',
  outfile: bundle,
  plugins: [goldenPlugin],
  logLevel: 'warning'
})

rmSync(outDir, { recursive: true, force: true })
mkdirSync(outDir, { recursive: true })
const zones = ['Asia/Tokyo', 'America/New_York']
zones.forEach((tz, index) => {
  execFileSync(process.execPath, [bundle, outDir, tz, index === 0 ? 'common' : ''], {
    stdio: 'inherit',
    env: { ...process.env, TZ: tz, LC_ALL: 'en_US.UTF-8', LANG: 'en_US.UTF-8' }
  })
})
rmSync(bundle, { force: true })
console.log(`golden fixtures written to ${path.relative(repo, outDir)}`)
