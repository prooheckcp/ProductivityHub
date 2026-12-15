import { G } from './state'
export const CATEGORY_AUTO_DETECT_SUPPORTED = true
export async function getAppCategory(appName: string, appPath: string | null): Promise<string | null> {
  return G.categoryOf(appName, appPath)
}
