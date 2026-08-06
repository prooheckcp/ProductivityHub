import { useEffect, useState } from 'react'
import type { JSX } from 'react'
import Modal from '../../components/Modal'
import AppIcon from './AppIcon'
import DetailPanel from './DetailPanel'
import type { AppDetailRange, AppDetailResult } from '@shared/types'

type AppDetailModalProps = {
  appName: string
  onClose: () => void
}

export default function AppDetailModal({ appName, onClose }: AppDetailModalProps): JSX.Element {
  const [range, setRange] = useState<AppDetailRange>('week')
  const [detail, setDetail] = useState<AppDetailResult | null>(null)

  useEffect(() => {
    let cancelled = false
    window.api.stats.getAppDetail(appName, range).then((result) => {
      if (!cancelled) setDetail(result)
    })
    return () => {
      cancelled = true
    }
  }, [appName, range])

  return (
    <Modal title={appName} onClose={onClose} width={680}>
      <DetailPanel
        range={range}
        onRangeChange={setRange}
        detail={detail}
        leading={<AppIcon path={detail?.appPath} label={appName} size={32} />}
      />
    </Modal>
  )
}
