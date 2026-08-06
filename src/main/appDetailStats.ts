import type { AppDetailRange, AppDetailResult } from '../shared/types'
import { currentAppUsage } from './appTracker'
import { listAppUsageSessions } from './store/appUsage'
import { buildIntervalDetail, type DetailInterval } from './intervalDetail'

export function getAppDetail(appName: string, range: AppDetailRange): AppDetailResult {
  const now = Date.now()
  const sessions = listAppUsageSessions().filter((session) => session.appName === appName)
  const live = currentAppUsage()
  const isLiveMatch = live?.appName === appName
  const appPath = sessions.find((session) => session.appPath)?.appPath ?? (isLiveMatch ? live!.appPath : null)

  const intervals: DetailInterval[] = sessions.map((session) => ({
    startedAt: session.startedAt,
    endedAt: session.endedAt
  }))
  if (isLiveMatch) intervals.push({ startedAt: live!.startedAt, endedAt: now })

  return { appName, appPath, range, ...buildIntervalDetail(intervals, range) }
}
