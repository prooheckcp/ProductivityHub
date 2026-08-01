import { useCallback, useEffect, useMemo, useState } from 'react'
import type { JSX } from 'react'
import { useParams } from 'react-router-dom'
import PageHeader from '../components/PageHeader'
import Card from '../components/Card'
import EmptyState from '../components/EmptyState'
import IconSelect, { type IconOption } from '../components/IconSelect'
import { useAuth } from '../auth/AuthContext'
import { useProfile } from '../auth/ProfileContext'
import {
  fetchLeaderboard,
  fetchLeaderboardCountries,
  fetchLeaderboardItems,
  fetchMyRank
} from '../leaderboard/leaderboardApi'
import { useLeaderboardAppIcons } from '../leaderboard/useLeaderboardAppIcons'
import { useLeaderboardItemUsage } from '../leaderboard/leaderboardUsage'
import type { LeaderboardEntry, LeaderboardPeriod } from '@shared/types'
import type { LeaderboardCategory } from '@shared/appLeaderboardCatalog'
import { countryFlag, countryName } from '@shared/countries'
import { resolveAvatar } from '../assets/avatarTemplates'
import { languageIcon } from '../assets/langIcons'
import { formatDuration } from '../utils/format'
import './Leaderboard.css'

const PERIODS: { key: LeaderboardPeriod; label: string }[] = [
  { key: 'all', label: 'All time' },
  { key: 'weekly', label: 'This week' },
  { key: 'daily', label: 'Today' }
]

const CATEGORY_META: Record<LeaderboardCategory, { title: string; itemLabel: string; noun: string }> = {
  code: { title: 'Code', itemLabel: 'Language', noun: 'coding time' },
  devtools: { title: 'Developer Tools', itemLabel: 'Tool', noun: 'tool time' },
  games: { title: 'Games', itemLabel: 'Game', noun: 'game time' }
}

function parseCategory(raw: string | undefined): LeaderboardCategory {
  return raw === 'devtools' || raw === 'games' ? raw : 'code'
}

function rankClass(rank: number): string {
  if (rank === 1) return 'lb-row--gold'
  if (rank === 2) return 'lb-row--silver'
  if (rank === 3) return 'lb-row--bronze'
  return ''
}

function initials(name: string): string {
  const parts = name.trim().split(/\s+/)
  const chars = parts.length > 1 ? parts[0][0] + parts[1][0] : name.slice(0, 2)
  return chars.toUpperCase()
}

export default function Leaderboard(): JSX.Element {
  const { category: rawCategory } = useParams()
  const category = parseCategory(rawCategory)
  const meta = CATEGORY_META[category]
  const { status } = useAuth()
  const { profile } = useProfile()
  const signedIn = status === 'authenticated'

  const [items, setItems] = useState<string[]>([])
  const [countries, setCountries] = useState<string[]>([])
  const [item, setItem] = useState<string>('')
  const [country, setCountry] = useState<string>('') // '' = all countries
  const [period, setPeriod] = useState<LeaderboardPeriod>('all')

  const [entries, setEntries] = useState<LeaderboardEntry[]>([])
  const [myRank, setMyRank] = useState<{ rank: number; ms: number } | null>(null)
  const [loading, setLoading] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const [refreshTick, setRefreshTick] = useState(0)

  // Reset all category-scoped state when switching categories so the previous
  // category's items/rows never leak (e.g. code languages showing under Games).
  useEffect(() => {
    setItem('')
    setItems([])
    setEntries([])
    setMyRank(null)
    setError(null)
  }, [category])

  // Load the available items + countries for this category.
  useEffect(() => {
    if (!signedIn) return
    let cancelled = false
    Promise.all([fetchLeaderboardItems(category), fetchLeaderboardCountries(category)])
      .then(([its, ctys]) => {
        if (cancelled) return
        setItems(its)
        setCountries(ctys)
      })
      .catch((e) => !cancelled && setError(e.message))
    return () => {
      cancelled = true
    }
  }, [signedIn, category, refreshTick])

  // Load the ranked list + the user's own rank whenever filters change.
  useEffect(() => {
    if (!signedIn || !item) return
    let cancelled = false
    setLoading(true)
    setError(null)
    const q = { category, item, country: country || null, period }
    Promise.all([fetchLeaderboard({ ...q, limit: 100 }), fetchMyRank(q)])
      .then(([rows, rank]) => {
        if (cancelled) return
        setEntries(rows)
        setMyRank(rank)
      })
      .catch((e) => !cancelled && setError(e.message))
      .finally(() => !cancelled && setLoading(false))
    return () => {
      cancelled = true
    }
  }, [signedIn, category, item, country, period, refreshTick])

  // Dev tools & games are real desktop apps. Ones installed here use the icon
  // this machine already resolved on the Stats page (same cache, no second
  // lookup); the rest use icons other users contributed for them.
  const appIcons = useLeaderboardAppIcons(category, signedIn)
  const itemIcon = useCallback(
    (it: string): string | null => (category === 'code' ? languageIcon(it) : appIcons[it] ?? null),
    [category, appIcons]
  )

  const iconUrl = item ? itemIcon(item) : null
  const scopeLabel = useMemo(
    () => (country ? `${countryName(country)} · ${item}` : `Worldwide · ${item}`),
    [country, item]
  )

  // People care most about the boards they're actually on, so the filter leads
  // with the items they've tracked the most time in. Items with no local time
  // keep the order the catalog/DB gave them, after the ones they do use.
  const { ms: myItemMs, ready: usageReady } = useLeaderboardItemUsage(category)
  const sortedItems = useMemo(
    () =>
      items
        .map((it, index) => ({ it, index, ms: myItemMs[it.toLowerCase()] ?? 0 }))
        .sort((a, b) => b.ms - a.ms || a.index - b.index)
        .map((e) => e.it),
    [items, myItemMs]
  )

  // Default to the top item — but only once usage has settled, so the selection
  // doesn't jump from the raw first item to the user's most-used one.
  useEffect(() => {
    if (!usageReady || item || !sortedItems.length) return
    setItem(sortedItems[0])
  }, [usageReady, item, sortedItems])

  const itemOptions = useMemo<IconOption[]>(
    () => sortedItems.map((it) => ({ value: it, label: it, iconUrl: itemIcon(it) })),
    [sortedItems, itemIcon]
  )
  const countryOptions = useMemo<IconOption[]>(
    () => [
      { value: '', label: 'All countries', emoji: '🌍' },
      ...countries.map((c) => ({ value: c, label: countryName(c), emoji: countryFlag(c) }))
    ],
    [countries]
  )

  if (!signedIn) {
    return (
      <>
        <PageHeader title="Leaderboards" subtitle="See how your time stacks up." />
        <Card className="lb-card">
          <EmptyState
            title="Sign in to compete"
            description="Leaderboards rank your tracked time against everyone else. Sign in to appear on the board and see your world rank."
          />
        </Card>
      </>
    )
  }

  return (
    <>
      <PageHeader title={`${meta.title} leaderboard`} subtitle={`Your tracked ${meta.noun}, ranked against the world.`} />

      {/* Your rank banner */}
      <Card className="lb-card lb-myrank">
        {iconUrl && <img className="lb-myrank__item-icon" src={iconUrl} alt="" />}
        <div className="lb-myrank__left">
          <span className="lb-myrank__label">Your {country ? countryName(country) : 'world'} rank</span>
          <span className="lb-myrank__scope">
            {scopeLabel} · {PERIODS.find((p) => p.key === period)?.label}
          </span>
        </div>
        <div className="lb-myrank__value">
          {myRank ? (
            <>
              <span className="lb-myrank__rank">#{myRank.rank}</span>
              <span className="lb-myrank__time">{formatDuration(myRank.ms)}</span>
            </>
          ) : (
            <span className="lb-myrank__none">Not ranked yet</span>
          )}
        </div>
      </Card>

      {/* Filters */}
      <Card className="lb-card lb-filters">
        <div className="lb-filter">
          <label>{meta.itemLabel}</label>
          <IconSelect
            value={item}
            options={itemOptions}
            onChange={setItem}
            disabled={!items.length}
            placeholder={items.length ? 'Select…' : 'No data yet'}
            ariaLabel={meta.itemLabel}
          />
        </div>

        <div className="lb-filter">
          <label>Country</label>
          <IconSelect value={country} options={countryOptions} onChange={setCountry} ariaLabel="Country" />
        </div>

        <div className="lb-periods" role="tablist">
          {PERIODS.map((p) => (
            <button
              key={p.key}
              type="button"
              role="tab"
              aria-selected={period === p.key}
              className={'lb-period' + (period === p.key ? ' lb-period--active' : '')}
              onClick={() => setPeriod(p.key)}
            >
              {p.label}
            </button>
          ))}
        </div>

        <button type="button" className="lb-refresh" onClick={() => setRefreshTick((t) => t + 1)} title="Refresh">
          ↻
        </button>
      </Card>

      {/* Ranked list */}
      <Card className="lb-card">
        {error && <p className="lb-error">{error}</p>}
        {!error && loading && <p className="lb-loading">Loading…</p>}
        {!error && !loading && entries.length === 0 && (
          <EmptyState
            title="No entries yet"
            description={`Nobody has tracked ${meta.noun} for this filter yet. Track some and check back!`}
          />
        )}
        {!error && !loading && entries.length > 0 && (
          <ul className="lb-list">
            {entries.map((entry) => {
              const name = entry.username || 'Anonymous'
              const isMe = entry.userId === profile?.id
              return (
                <li key={entry.userId} className={'lb-row ' + rankClass(entry.rank) + (isMe ? ' lb-row--me' : '')}>
                  <span className="lb-row__rank">
                    {entry.rank <= 3 ? <span className="lb-medal">{['🥇', '🥈', '🥉'][entry.rank - 1]}</span> : `#${entry.rank}`}
                  </span>
                  <span className="lb-row__avatar">
                    {resolveAvatar(entry.avatarUrl) ? (
                      <img src={resolveAvatar(entry.avatarUrl) as string} alt="" />
                    ) : (
                      <span>{initials(name)}</span>
                    )}
                  </span>
                  <span className="lb-row__name">
                    {name}
                    {isMe && <span className="lb-row__you">You</span>}
                  </span>
                  <span className="lb-row__country" title={countryName(entry.country)}>
                    {countryFlag(entry.country)}
                  </span>
                  <span className="lb-row__time">{formatDuration(entry.ms)}</span>
                </li>
              )
            })}
          </ul>
        )}
      </Card>
    </>
  )
}
