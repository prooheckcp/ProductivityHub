import { useEffect, useState } from 'react'
import type { JSX } from 'react'
import Modal from '../../components/Modal'
import Card from '../../components/Card'
import EmptyState from '../../components/EmptyState'
import DetailPanel from './DetailPanel'
import { getLanguageIcon } from './languageIcons'
import { formatDuration } from '../../utils/format'
import type { AppDetailRange, LanguageDetailResult } from '@shared/types'

type LanguageDetailModalProps = {
  language: string
  onClose: () => void
}

export default function LanguageDetailModal({ language, onClose }: LanguageDetailModalProps): JSX.Element {
  const [range, setRange] = useState<AppDetailRange>('week')
  const [detail, setDetail] = useState<LanguageDetailResult | null>(null)
  const Icon = getLanguageIcon(language)

  useEffect(() => {
    let cancelled = false
    window.api.stats.getLanguageDetail(language, range).then((result) => {
      if (!cancelled) setDetail(result)
    })
    return () => {
      cancelled = true
    }
  }, [language, range])

  const byProject = detail?.byProject ?? []
  const topProjectMs = byProject[0]?.ms ?? 0

  return (
    <Modal title={language} onClose={onClose} width={680}>
      <DetailPanel
        range={range}
        onRangeChange={setRange}
        detail={detail}
        leading={
          <span className="detail-panel__badge">
            <Icon size={22} />
          </span>
        }
      >
        <div className="detail-panel__section">
          <h3 className="detail-panel__section-title">Projects using {language}</h3>
          <Card>
            {byProject.length === 0 ? (
              <EmptyState title={`No ${language} tracked in this range`} />
            ) : (
              <ul className="stats-list">
                {byProject.map((entry) => (
                  <li key={entry.key}>
                    <div className="stats-list__row">
                      <span className="stats-list__label">{entry.label}</span>
                      <div className="stats-list__bar-track">
                        <div
                          className="stats-list__bar-fill"
                          // topProjectMs is the first entry's total, so the
                          // leader always fills the track and the rest read as
                          // a share of it.
                          style={{ width: `${topProjectMs > 0 ? (entry.ms / topProjectMs) * 100 : 0}%` }}
                        />
                      </div>
                      <div className="stats-list__value">{formatDuration(entry.ms)}</div>
                    </div>
                  </li>
                ))}
              </ul>
            )}
          </Card>
          {detail !== null && detail.importedMs > 0 && (
            <p className="detail-panel__note">
              Includes {formatDuration(detail.importedMs)} imported from WakaTime, which carries no project
              attribution — it all lands in a single bucket.
            </p>
          )}
        </div>
      </DetailPanel>
    </Modal>
  )
}
