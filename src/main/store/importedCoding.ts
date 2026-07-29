import type { ImportedCodingDay, WakaTimeImportState } from '../../shared/types'
import { dataFile } from './paths'
import { readJsonFile, writeJsonFile } from './jsonFile'

// Deliberately a separate file from coding-sessions.json: appendCodingSession
// rewrites that whole array roughly once a minute while the user is typing, and
// folding years of imported history into it would mean rewriting megabytes per
// minute for data that never changes.
const daysFile = (): string => dataFile('imported-coding.json')
const stateFile = (): string => dataFile('wakatime-import.json')

export function listImportedCodingDays(): ImportedCodingDay[] {
  return readJsonFile<ImportedCodingDay[]>(daysFile(), [])
}

export function replaceImportedCodingDays(days: ImportedCodingDay[]): void {
  writeJsonFile(daysFile(), days)
}

export function getWakaTimeImportState(): WakaTimeImportState {
  return readJsonFile<WakaTimeImportState>(stateFile(), { status: 'idle' })
}

export function setWakaTimeImportState(state: WakaTimeImportState): void {
  writeJsonFile(stateFile(), state)
}
