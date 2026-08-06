import type { JSX, ReactNode } from 'react'
import Card from '../../components/Card'
import StatsChart from './StatsChart'
import { formatDuration } from '../../utils/format'
import type { AppDetailRange, TimeDetail } from '@shared/types'
import './DetailPanel.css'

// The body every "how did this thing's time spread out" modal shares — apps,
// timers and coding languages. They differ only in what sits in the header and
// whether they append extra sections, so those are slots rather than variants.

export const DETAIL_RANGES: { key: AppDetailRange; label: string }[] = [
  { key: 'today', label: 'Today' },
  { key: 'week', label: 'Week' },
  { key: 'month', label: 'Month' },
  { key: 'year', label: 'Year' },
  { key: 'all', label: 'All time' }
]

const RANGE_WINDOW_LABEL: Record<AppDetailRange, string> = {
  today: 'today',
  week: 'this week',
  month: 'this month',
  year: 'this year',
  all: 'all time'
}

type DetailPanelProps = {
  range: AppDetailRange
  onRangeChange: (range: AppDetailRange) => void
  detail: TimeDetail | null
  /** Icon or badge shown to the left of the range tabs. */
  leading?: ReactNode
  /** Extra sections rendered under the breakdown chart. */
  children?: ReactNode
}

export default function DetailPanel({
  range,
  onRangeChange,
  detail,
  leading,
  children
}: DetailPanelProps): JSX.Element {
  return (
    <div className="detail-panel">
      <div className="detail-panel__top">
        {leading}
        <div className="detail-panel__ranges" role="tablist">
          {DETAIL_RANGES.map((option) => (
            <button
              key={option.key}
              type="button"
              role="tab"
              aria-selected={range === option.key}
              className={'detail-panel__range' + (range === option.key ? ' detail-panel__range--active' : '')}
              onClick={() => onRangeChange(option.key)}
            >
              {option.label}
            </button>
          ))}
        </div>
      </div>

      <div className="detail-panel__tiles">
        <div className="detail-panel__tile">
          <p className="detail-panel__tile-value">{formatDuration(detail?.windowMs ?? 0)}</p>
          <p className="detail-panel__tile-label">Tracked {RANGE_WINDOW_LABEL[range]}</p>
        </div>
        <div className="detail-panel__tile">
          <p className="detail-panel__tile-value">{formatDuration(Math.round(detail?.averageMs ?? 0))}</p>
          <p className="detail-panel__tile-label">Average per {detail?.averageUnit ?? 'day'}</p>
        </div>
        <div className="detail-panel__tile">
          <p className="detail-panel__tile-value">{formatDuration(detail?.totalMs ?? 0)}</p>
          <p className="detail-panel__tile-label">Total (all time)</p>
        </div>
      </div>

      <div className="detail-panel__section">
        <h3 className="detail-panel__section-title">{detail?.breakdownTitle ?? 'Breakdown'}</h3>
        <Card>
          {/* 40 bars covers the widest bucket count (30 days) without truncating. */}
          <StatsChart entries={detail?.breakdown ?? []} view="bar" limit={40} showTickIcons={false} />
        </Card>
      </div>

      {children}
    </div>
  )
}
