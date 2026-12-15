// Shared mutable state between the harness and the stubs.
/* eslint-disable @typescript-eslint/no-explicit-any */
export type GoldenState = {
  now: number
  files: Record<string, string>
  log: any[]
  logging: boolean
  uuid: number
  activeApp: () => { name: string; path: string | null } | null
  liveApp: { appName: string; appPath: string | null; startedAt: number } | null
  liveCoding: any | null
  categoryOf: (appName: string, appPath: string | null) => string | null
  mdls: Record<string, string | null>
  upserts: { table: string; rows: any[] }[]
}

const g = globalThis as any
if (!g.__golden) {
  g.__golden = {
    now: 0,
    files: {},
    log: [],
    logging: false,
    uuid: 0,
    activeApp: () => null,
    liveApp: null,
    liveCoding: null,
    categoryOf: () => null,
    mdls: {},
    upserts: []
  } satisfies GoldenState
}
export const G: GoldenState = g.__golden

export function record(entry: any): void {
  if (G.logging) G.log.push(entry)
}
