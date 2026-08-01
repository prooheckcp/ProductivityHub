import { useCallback, useEffect, useRef, useState } from 'react'
import type { JSX } from 'react'
import Card from '../../components/Card'
import Button from '../../components/Button'
import type { WakaTimeImportState } from '@shared/types'
import { useAuth } from '../../auth/AuthContext'
import { formatDuration } from '../../utils/format'
import { fetchImportStatus, resumeImport, runImport, WakaTimeImportError } from '../../wakatime/importClient'
import { ChartIcon } from '../../components/icons'
import './WakaTimeImportCard.css'

const API_KEY_URL = 'https://wakatime.com/api-key'

function formatDay(date: string): string {
  const [year, month, day] = date.split('-').map(Number)
  if (!year || !month || !day) return date
  return new Date(year, month - 1, day).toLocaleDateString(undefined, {
    year: 'numeric',
    month: 'short',
    day: 'numeric'
  })
}

export default function WakaTimeImportCard(): JSX.Element | null {
  const { status: authStatus, supabaseEnabled } = useAuth()
  const [state, setState] = useState<WakaTimeImportState>({ status: 'idle' })
  const [apiKey, setApiKey] = useState('')
  const [busy, setBusy] = useState(false)
  // Polling loops check this so navigating away stops them cleanly instead of
  // writing state into an unmounted component.
  const mounted = useRef(true)

  const isAuthenticated = authStatus === 'authenticated'

  const persistProgress = useCallback((dumpId: string | null, percent: number) => {
    void window.api.wakatime.updateProgress(dumpId, percent)
    if (!mounted.current) return
    setState((previous) =>
      previous.status === 'pending'
        ? { ...previous, dumpId, percent }
        : { status: 'pending', dumpId, startedAt: Date.now(), percent }
    )
  }, [])

  const finish = useCallback(async (result: Awaited<ReturnType<typeof runImport>>) => {
    await window.api.wakatime.saveImport(result.days, result.summary)
    if (mounted.current) setState({ status: 'done', summary: result.summary })
  }, [])

  const fail = useCallback(async (error: unknown) => {
    // 'paused' just means the user navigated away mid-poll — the dump keeps
    // building on WakaTime's side and we pick it up on the next mount.
    if (error instanceof WakaTimeImportError && error.message === 'paused') return
    const message = error instanceof Error ? error.message : String(error)
    await window.api.wakatime.fail(message)
    if (mounted.current) setState({ status: 'error', message })
  }, [])

  // On mount: trust the server about whether an import already happened (local
  // state is gone after a reinstall, but the server row is the real record), then
  // resume any dump that was still building when the app last closed.
  useEffect(() => {
    mounted.current = true
    let cancelled = false

    async function bootstrap(): Promise<void> {
      const local = await window.api.wakatime.getState()
      if (!cancelled) setState(local)
      if (!isAuthenticated) return

      if (local.status !== 'done') {
        try {
          const remote = await fetchImportStatus()
          if (remote.imported && remote.summary && !cancelled) {
            setState({ status: 'done', summary: remote.summary })
            return
          }
        } catch {
          // Offline or function not deployed — fall back to local state.
        }
      }

      const { state: resumeState, apiKey: storedKey } = await window.api.wakatime.resume()
      if (cancelled || resumeState.status !== 'pending') return
      if (!storedKey) {
        // Pending, but the key is unrecoverable (safeStorage unavailable, or the
        // file was cleared). Without this the card would show a progress bar
        // forever with no way back to the form.
        await window.api.wakatime.fail('The import was interrupted. Paste your API key to start again.')
        if (!cancelled) {
          setState({ status: 'error', message: 'The import was interrupted. Paste your API key to start again.' })
        }
        return
      }
      setBusy(true)
      try {
        const firstTracked = await window.api.wakatime.firstTrackedDate()
        const result = await resumeImport(
          storedKey,
          firstTracked,
          resumeState.dumpId,
          persistProgress,
          () => mounted.current
        )
        await finish(result)
      } catch (error) {
        await fail(error)
      } finally {
        if (!cancelled) setBusy(false)
      }
    }

    void bootstrap()
    return () => {
      cancelled = true
      mounted.current = false
    }
  }, [isAuthenticated, persistProgress, finish, fail])

  async function handleImport(): Promise<void> {
    const key = apiKey.trim()
    if (key.length === 0) return
    setBusy(true)
    setState({ status: 'pending', dumpId: null, startedAt: Date.now(), percent: 0 })
    try {
      await window.api.wakatime.beginImport(key)
      const firstTracked = await window.api.wakatime.firstTrackedDate()
      const result = await runImport(key, firstTracked, persistProgress, () => mounted.current)
      await finish(result)
      setApiKey('')
    } catch (error) {
      await fail(error)
    } finally {
      setBusy(false)
    }
  }

  // Nothing to offer without an account: the import is only trustworthy because
  // the server writes the leaderboard row, and that needs a signed-in user.
  if (!supabaseEnabled) return null

  return (
    <Card className="settings__card">
      <h2 className="settings__section-title">
        <ChartIcon size={16} />
        Import your history from WakaTime
      </h2>
      <p className="settings__section-description">
        Already tracked your coding time with WakaTime? Bring those hours across so your languages
        and leaderboard rank include everything you did before Shiba Track. Only days from before you
        started using Shiba Track are imported, so nothing is counted twice.
      </p>

      {state.status === 'done' ? (
        <div className="wakatime__done">
          <p className="wakatime__headline">
            {formatDuration(state.summary.totalMs)} imported across {state.summary.days} days
          </p>
          {/* The cutoff is exclusive — days on or after it were tracked here. */}
          <p className="wakatime__sub">Covers everything before {formatDay(state.summary.cutoffDate)}.</p>
          {state.summary.topLanguages.length > 0 && (
            <ul className="wakatime__languages">
              {state.summary.topLanguages.map((entry) => (
                <li key={entry.language}>
                  <span>{entry.language}</span>
                  <span>{formatDuration(entry.ms)}</span>
                </li>
              ))}
            </ul>
          )}
          {state.summary.skippedMs > 0 && (
            <p className="wakatime__sub">
              {formatDuration(state.summary.skippedMs)} was in languages Shiba Track doesn't track, so
              it was left out.
            </p>
          )}
        </div>
      ) : state.status === 'pending' || busy ? (
        <div className="wakatime__progress">
          <div className="wakatime__bar">
            <div
              className="wakatime__bar-fill"
              style={{ width: `${state.status === 'pending' ? Math.max(5, state.percent) : 5}%` }}
            />
          </div>
          <p className="wakatime__sub">
            WakaTime is packing up your history
            {state.status === 'pending' && state.percent > 0 ? ` — ${Math.round(state.percent)}%` : ''}. This
            usually takes a few minutes. You can leave this page; we'll pick it back up when you
            return.
          </p>
        </div>
      ) : !isAuthenticated ? (
        <p className="wakatime__sub">Sign in to your Shiba Track account to import your history.</p>
      ) : (
        <>
          <div className="wakatime__form">
            <input
              type="text"
              className="wakatime__input"
              placeholder="Paste your WakaTime API key"
              value={apiKey}
              onChange={(event) => setApiKey(event.target.value)}
              onKeyDown={(event) => {
                if (event.key === 'Enter') void handleImport()
              }}
              autoComplete="off"
              spellCheck={false}
            />
            <Button variant="primary" onClick={() => void handleImport()} disabled={apiKey.trim().length === 0}>
              Import my history
            </Button>
          </div>
          <a href={API_KEY_URL} target="_blank" rel="noreferrer" className="wakatime__link">
            Where do I find my API key?
          </a>
          {state.status === 'error' && <p className="wakatime__error">{state.message}</p>}
        </>
      )}
    </Card>
  )
}
