import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import { THEME_PREVIEWS } from './themePreviews'

// Renders a theme's painted "postcard" into a canvas that fills the swatch.
// Drawn once (per size), so it's cheap even with the whole theme grid on screen.
export default function ThemeSwatchPreview({ themeId }: { themeId: string }): JSX.Element | null {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)
  const paint = THEME_PREVIEWS[themeId]

  useEffect(() => {
    const canvas = canvasRef.current
    if (!canvas || !paint) return
    const ctx = canvas.getContext('2d')
    if (!ctx) return

    const draw = (): void => {
      const w = canvas.clientWidth
      const h = canvas.clientHeight
      if (w === 0 || h === 0) return
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      canvas.width = w * dpr
      canvas.height = h * dpr
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0)
      ctx.clearRect(0, 0, w, h)
      paint(ctx, w, h)
    }

    draw()
    const ro = new ResizeObserver(draw)
    ro.observe(canvas)
    return () => ro.disconnect()
  }, [paint])

  if (!paint) return null
  return <canvas ref={canvasRef} className="gradient-swatch__preview" aria-hidden="true" />
}
