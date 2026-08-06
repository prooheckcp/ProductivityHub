import { useEffect, useState } from 'react'
import type { JSX } from 'react'
import Modal from '../../components/Modal'
import DetailPanel from './DetailPanel'
import { TimerIcon } from '../../components/icons'
import type { AppDetailRange, TimerDetailResult } from '@shared/types'

type TimerDetailModalProps = {
  /** The timer's id — not its name, so a renamed timer keeps one history. */
  timerId: string
  /** Name to show until the query comes back. */
  fallbackName: string
  onClose: () => void
}

export default function TimerDetailModal({ timerId, fallbackName, onClose }: TimerDetailModalProps): JSX.Element {
  const [range, setRange] = useState<AppDetailRange>('week')
  const [detail, setDetail] = useState<TimerDetailResult | null>(null)

  useEffect(() => {
    let cancelled = false
    window.api.stats.getTimerDetail(timerId, range).then((result) => {
      if (!cancelled) setDetail(result)
    })
    return () => {
      cancelled = true
    }
  }, [timerId, range])

  return (
    <Modal title={detail?.name ?? fallbackName} onClose={onClose} width={680}>
      <DetailPanel
        range={range}
        onRangeChange={setRange}
        detail={detail}
        leading={
          <span className="detail-panel__badge">
            <TimerIcon size={20} />
          </span>
        }
      >
        {detail?.deleted && (
          <p className="detail-panel__note">
            This timer has been deleted — you’re looking at the sessions it left behind.
          </p>
        )}
      </DetailPanel>
    </Modal>
  )
}
