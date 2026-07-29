import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A playable pixel-art platformer behind the app: the hero auto-runs across
// procedurally generated terrain — click (anywhere) to jump over the gaps and
// grab coins. Fall in a pit and you respawn on the next solid ground.
const TILE = 52
const SCROLL = 3
const GRAVITY = 0.72
const JUMP = -13
const HERO_FRAC = 0.28

// Deterministic per-tile pseudo-randoms so terrain is stable as it scrolls.
function rand(i: number, salt: number): number {
  const x = Math.sin(i * 127.1 + salt * 311.7) * 43758.5453
  return x - Math.floor(x)
}
function isGap(i: number): boolean {
  if (i < 4) return false
  // No two gaps in a row (keeps it jumpable).
  return rand(i, 1) < 0.16 && rand(i - 1, 1) >= 0.16
}

function PlatformerDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let offset = 0
    let baseY = 0
    const hero = { y: 0, vy: 0, onGround: true }
    const collected = new Set<number>()
    let score = 0

    // Surface Y for a tile (raised blocks on some), or null for a gap.
    function surfaceY(i: number): number | null {
      if (isGap(i)) return null
      const raise = rand(i, 2) < 0.22 ? TILE : 0
      return baseY - raise
    }

    function heroScreenX(): number {
      return Math.round(width * HERO_FRAC)
    }
    function heroTileIndex(): number {
      return Math.floor((offset + heroScreenX()) / TILE)
    }

    function build(): void {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      width = window.innerWidth
      height = window.innerHeight
      canvas!.width = width * dpr
      canvas!.height = height * dpr
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
      baseY = height - 96
      hero.y = baseY - 40
      hero.vy = 0
    }

    function jump(): void {
      if (hero.onGround) {
        hero.vy = JUMP
        hero.onGround = false
      }
    }

    function respawn(): void {
      // Find the next solid tile ahead and drop the hero onto it.
      let i = heroTileIndex()
      let guard = 0
      while (isGap(i) && guard++ < 200) i++
      offset = i * TILE - heroScreenX()
      hero.y = (surfaceY(i) ?? baseY) - 40
      hero.vy = 0
      hero.onGround = true
    }

    function tick(now: number): void {
      offset += SCROLL
      ctx!.clearRect(0, 0, width, height)

      // parallax clouds
      ctx!.fillStyle = 'rgba(255,255,255,0.7)'
      for (let k = 0; k < 5; k++) {
        const cx = ((k * 340 - offset * 0.2) % (width + 200) + width + 200) % (width + 200) - 100
        const cy = 60 + ((k * 53) % 120)
        ctx!.beginPath()
        ctx!.arc(cx, cy, 20, 0, Math.PI * 2)
        ctx!.arc(cx + 22, cy + 4, 16, 0, Math.PI * 2)
        ctx!.arc(cx - 22, cy + 4, 16, 0, Math.PI * 2)
        ctx!.fill()
      }

      // parallax back hills (pixel steps)
      ctx!.fillStyle = 'rgba(90,160,90,0.35)'
      const hillStep = 40
      for (let x = 0; x < width; x += hillStep) {
        const i = Math.floor((offset * 0.4 + x) / hillStep)
        const h = 70 + Math.round(rand(i, 7) * 5) * 16
        ctx!.fillRect(x, height - h, hillStep + 1, h)
      }

      // terrain tiles
      const startTile = Math.floor(offset / TILE) - 1
      const endTile = Math.ceil((offset + width) / TILE) + 1
      for (let i = startTile; i <= endTile; i++) {
        const top = surfaceY(i)
        if (top === null) continue
        const x = i * TILE - offset
        // grass cap + dirt body (pixel look)
        ctx!.fillStyle = '#6ab04c'
        ctx!.fillRect(x, top, TILE, 12)
        ctx!.fillStyle = '#8d5a2b'
        ctx!.fillRect(x, top + 12, TILE, height - top - 12)
        ctx!.fillStyle = 'rgba(0,0,0,0.08)'
        ctx!.fillRect(x, top + 12, 3, height - top - 12)

        // coin
        if (rand(i, 3) < 0.14 && !collected.has(i)) {
          const coinX = x + TILE / 2
          const coinY = top - 42 + Math.sin(now / 200 + i) * 3
          ctx!.fillStyle = '#ffd54a'
          ctx!.beginPath()
          ctx!.arc(coinX, coinY, 9, 0, Math.PI * 2)
          ctx!.fill()
          ctx!.fillStyle = '#e0a92e'
          ctx!.fillRect(coinX - 2, coinY - 5, 4, 10)
          const hx = heroScreenX()
          if (Math.abs(coinX - hx) < 22 && Math.abs(coinY - hero.y) < 30) {
            collected.add(i)
            score += 1
          }
        }
      }

      // hero physics
      hero.vy += GRAVITY
      hero.y += hero.vy
      const under = surfaceY(heroTileIndex())
      if (under !== null && hero.y + 40 >= under && hero.vy >= 0) {
        hero.y = under - 40
        hero.vy = 0
        hero.onGround = true
      } else {
        hero.onGround = false
      }
      if (hero.y > height + 80) respawn()

      // hero (pixel character)
      const hx = heroScreenX()
      const hy = hero.y
      const run = Math.floor(now / 110) % 2 === 0
      ctx!.fillStyle = '#e94f4f' // hat/cap
      ctx!.fillRect(hx - 10, hy, 20, 8)
      ctx!.fillStyle = '#ffd9b0' // face
      ctx!.fillRect(hx - 8, hy + 8, 16, 12)
      ctx!.fillStyle = '#2f6fed' // body
      ctx!.fillRect(hx - 9, hy + 20, 18, 16)
      ctx!.fillStyle = '#1b3f8f' // legs (2-frame run)
      if (hero.onGround && run) {
        ctx!.fillRect(hx - 9, hy + 36, 8, 10)
        ctx!.fillRect(hx + 3, hy + 36, 6, 6)
      } else {
        ctx!.fillRect(hx - 9, hy + 36, 7, 8)
        ctx!.fillRect(hx + 2, hy + 36, 7, 8)
      }

      // score
      ctx!.fillStyle = 'rgba(255,255,255,0.9)'
      ctx!.font = 'bold 20px monospace'
      ctx!.textAlign = 'left'
      ctx!.fillText(`★ ${score}`, 18, 34)

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousedown', jump)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousedown', jump)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const platformer: Gradient = {
  id: 'platformer',
  name: 'Pixel Quest 🎮',
  stops: ['#7ec0ff', '#c8f0a0'],
  contrast: '#123',
  kind: 'effect',
  decoration: 'platformer',
  unlockedBy: 'games-100h',
  backgroundCss: 'linear-gradient(180deg, #7ec0ff 0%, #a9dcff 60%, #d7f3b0 100%)',
  cardTint: '#eaf6ff',
  Decoration: PlatformerDecoration
}
