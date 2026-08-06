import type { JSX } from 'react'
import { Bar, BarChart, CartesianGrid, Cell, Legend, Pie, PieChart, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts'
import type { CodeStatsEntry } from '@shared/types'
import { CHART_PALETTE } from './palette'
import { getLanguageIcon } from './languageIcons'
import type { ChartView } from './StatsChart'
import { formatMinutes } from '../../utils/format'
import './StatsChart.css'

type CodeLanguageChartProps = {
  entries: CodeStatsEntry[]
  view: ChartView
  /** Called with the language key when a bar or slice is clicked. */
  onSelect?: (language: string) => void
}

type TickProps = {
  x?: number
  y?: number
  payload?: { value: string }
}

function LanguageTick({ x = 0, y = 0, payload }: TickProps): JSX.Element {
  const value = payload?.value ?? ''
  const Icon = getLanguageIcon(value)
  return (
    <foreignObject x={x - 36} y={y} width={72} height={46}>
      <div className="stats-chart__tick">
        <Icon size={16} />
        <span className="stats-chart__tick-label">{value}</span>
      </div>
    </foreignObject>
  )
}

type LegendPayloadEntry = { value: string; color: string }

function LanguageLegend({ payload }: { payload?: LegendPayloadEntry[] }): JSX.Element {
  return (
    <ul className="stats-chart__legend">
      {(payload ?? []).map((entry) => {
        const Icon = getLanguageIcon(entry.value)
        return (
          <li key={entry.value} className="stats-chart__legend-item">
            <span className="stats-chart__legend-swatch" style={{ background: entry.color }} />
            <Icon size={14} />
            <span className="stats-chart__legend-label">{entry.value}</span>
          </li>
        )
      })}
    </ul>
  )
}

export default function CodeLanguageChart({ entries, view, onSelect }: CodeLanguageChartProps): JSX.Element {
  const shown = entries.slice(0, 8)
  const data = shown.map((entry) => ({ name: entry.label, entryKey: entry.key, minutes: Math.round(entry.ms / 60000) }))

  if (data.length === 0) {
    return <div className="stats-chart stats-chart--empty">No data in this range yet.</div>
  }

  const cursor = onSelect ? 'pointer' : undefined
  // Recharts types the click argument as its own sector/rectangle shape rather
  // than the datum, and puts the original row on `payload` for bars while
  // spreading it for pie slices — so accept `unknown` and check both places.
  function handleClick(data: unknown): void {
    const item = data as { entryKey?: string; payload?: { entryKey?: string } } | undefined
    const entryKey = item?.entryKey ?? item?.payload?.entryKey
    if (entryKey) onSelect?.(entryKey)
  }

  if (view === 'pie') {
    return (
      <div className="stats-chart">
        <ResponsiveContainer width="100%" height={260}>
          <PieChart>
            <Pie
              data={data}
              dataKey="minutes"
              nameKey="name"
              innerRadius={50}
              outerRadius={90}
              paddingAngle={2}
              onClick={handleClick}
              cursor={cursor}
            >
              {data.map((_, index) => (
                <Cell key={index} fill={CHART_PALETTE[index % CHART_PALETTE.length]} />
              ))}
            </Pie>
            <Tooltip formatter={(value) => [formatMinutes(Number(value)), 'Time']} />
            <Legend content={<LanguageLegend />} />
          </PieChart>
        </ResponsiveContainer>
      </div>
    )
  }

  return (
    <div className="stats-chart">
      <ResponsiveContainer width="100%" height={260}>
        <BarChart data={data} margin={{ bottom: 24 }}>
          <CartesianGrid strokeDasharray="3 3" stroke="var(--border)" vertical={false} />
          <XAxis dataKey="name" interval={0} height={50} tick={<LanguageTick />} />
          <YAxis tick={{ fontSize: 11 }} tickFormatter={(value) => formatMinutes(Number(value))} width={56} />
          <Tooltip formatter={(value) => [formatMinutes(Number(value)), 'Time']} />
          <Bar dataKey="minutes" fill="#6366f1" radius={[4, 4, 0, 0]} onClick={handleClick} cursor={cursor} />
        </BarChart>
      </ResponsiveContainer>
    </div>
  )
}
