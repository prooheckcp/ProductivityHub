import { G } from './state'
export function currentAppUsage(): { appName: string; appPath: string | null; startedAt: number } | null {
  return G.liveApp ? { ...G.liveApp } : null
}
