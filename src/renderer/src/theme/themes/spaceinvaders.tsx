import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A playable Space Invaders scene behind the app: move the cannon with your
// mouse (it tracks the pointer's X), click anywhere to fire an extra shot (it
// also auto-fires). Hits vaporize an invader, which then warps back in after a
// few seconds, so the fleet keeps thinning and refilling instead of needing a
// full wave reset. Clear every invader at once and you bank a wave bonus.
// Rendered on one canvas; input is read from window-level listeners so it works
// even though the decoration layer itself is click-through.
const COLS = 11
const ROWS = 4
const ALIEN = 26 // cell size
const GAP = 16
const BULLET_SPEED = 7
const AUTO_FIRE_MS = 650
const STEP_MS = 420 // fleet march interval
// How long a vaporized invader stays gone before it warps back in.
const RESPAWN_MS = 5200
const WARP_MS = 420 // materialize animation length
const WAVE_BONUS = 500
// Top rows are worth more, like the arcade original.
const ROW_POINTS = [30, 20, 10, 10]
const HI_SCORE_KEY = 'productivityhub.spaceinvaders.hiscore'
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
const HUD_LEFT = 240

type Alien = { col: number; row: number; alive: boolean; deadAt: number; warpAt: number }
type Bullet = { x: number; y: number }
type Boom = { x: number; y: number; t: number; points: number }

function readHiScore(): number {
  try {
    return Number(window.localStorage.getItem(HI_SCORE_KEY)) || 0
  } catch {
    return 0
  }
}

function writeHiScore(value: number): void {
  try {
    window.localStorage.setItem(HI_SCORE_KEY, String(value))
  } catch {
    // A decorative high score isn't worth surfacing a storage failure for.
  }
}

function SpaceInvadersDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let stars: { x: number; y: number; r: number }[] = []
    let aliens: Alien[] = []
    let bullets: Bullet[] = []
    let booms: Boom[] = []
    let offsetX = 0
    let offsetY = 0
    let dir = 1
    let lastFire = 0
    let lastStep = 0
    // The classic two-frame invader shuffle, done by squashing the single
    // sprite on alternating march steps instead of swapping to a second emoji.
    let stepPhase = 0
    let score = 0
    let wave = 1
    let hiScore = readHiScore()
    const mouse = { x: -1 }
    const fleetLeft = (): number => (width - (COLS * (ALIEN + GAP) - GAP)) / 2

    function resetFleet(): void {
      aliens = []
      for (let r = 0; r < ROWS; r++) {
        for (let c = 0; c < COLS; c++) aliens.push({ col: c, row: r, alive: true, deadAt: 0, warpAt: 0 })
      }
      offsetX = 0
      offsetY = 0
      dir = 1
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
      stars = Array.from({ length: 90 }, () => ({
        x: Math.random() * width,
        y: Math.random() * height,
        r: Math.random() * 1.4 + 0.3
      }))
      if (aliens.length === 0) resetFleet()
    }

    const alienX = (a: Alien): number => fleetLeft() + a.col * (ALIEN + GAP) + offsetX
    const alienY = (a: Alien): number => 70 + a.row * (ALIEN + GAP) + offsetY

    const cannonY = (): number => height - 46
    const cannonX = (): number => (mouse.x < 0 ? width / 2 : Math.max(20, Math.min(width - 20, mouse.x)))

    function fire(): void {
      bullets.push({ x: cannonX(), y: cannonY() - 12 })
    }

    function onMove(e: MouseEvent): void {
      mouse.x = e.clientX
    }
    function onDown(): void {
      fire()
    }

    function bankScore(points: number): void {
      score += points
      if (score > hiScore) {
        hiScore = score
        writeHiScore(hiScore)
      }
    }

    function step(now: number): void {
      // Warp back in anything that's been gone long enough.
      for (const a of aliens) {
        if (!a.alive && now - a.deadAt > RESPAWN_MS) {
          a.alive = true
          a.warpAt = now
        }
      }

      // March the fleet in discrete steps for that classic stutter.
      if (now - lastStep > STEP_MS) {
        lastStep = now
        stepPhase ^= 1
        offsetX += dir * 14
        const living = aliens.filter((a) => a.alive)
        if (living.length) {
          let minX = Infinity
          let maxX = -Infinity
          let maxY = -Infinity
          for (const a of living) {
            const ax = alienX(a)
            if (ax < minX) minX = ax
            if (ax + ALIEN > maxX) maxX = ax + ALIEN
            const ay = alienY(a)
            if (ay > maxY) maxY = ay
          }
          if (maxX > width - 20 || minX < 20) {
            dir *= -1
            offsetY += 18
          }
          // The fleet made it to the cannon line — regroup at the top.
          if (maxY > height - 120) {
            offsetX = 0
            offsetY = 0
            dir = 1
          }
        }
      }

      // Vaporizing the whole fleet between respawns earns a wave bonus and
      // drops a fresh formation in immediately.
      if (aliens.length > 0 && aliens.every((a) => !a.alive)) {
        wave += 1
        bankScore(WAVE_BONUS)
        resetFleet()
        for (const a of aliens) a.warpAt = now
      }

      if (now - lastFire > AUTO_FIRE_MS) {
        lastFire = now
        fire()
      }
    }

    function drawHud(): void {
      ctx!.textBaseline = 'alphabetic'
      ctx!.font = 'bold 13px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(138, 255, 193, 0.55)'
      ctx!.textAlign = 'left'
      ctx!.fillText('SCORE', HUD_LEFT, 28)
      ctx!.fillText(`WAVE ${wave}`, HUD_LEFT + 130, 28)
      ctx!.textAlign = 'right'
      ctx!.fillText('HI-SCORE', width - 24, 28)

      ctx!.font = 'bold 22px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(138, 255, 193, 0.9)'
      ctx!.textAlign = 'left'
      ctx!.fillText(String(score).padStart(5, '0'), HUD_LEFT, 52)
      ctx!.textAlign = 'right'
      ctx!.fillText(String(hiScore).padStart(5, '0'), width - 24, 52)

      // Thin scanline rule under the readout, like the arcade bezel.
      ctx!.strokeStyle = 'rgba(138, 255, 193, 0.18)'
      ctx!.lineWidth = 1
      ctx!.beginPath()
      ctx!.moveTo(HUD_LEFT, 62)
      ctx!.lineTo(width - 24, 62)
      ctx!.stroke()
    }

    function tick(now: number): void {
      step(now)
      ctx!.clearRect(0, 0, width, height)

      // starfield
      ctx!.fillStyle = 'rgba(255,255,255,0.5)'
      for (const s of stars) {
        ctx!.globalAlpha = 0.3 + 0.5 * Math.abs(Math.sin(now / 900 + s.x))
        ctx!.beginPath()
        ctx!.arc(s.x, s.y, s.r, 0, Math.PI * 2)
        ctx!.fill()
      }
      ctx!.globalAlpha = 1

      // aliens — one emoji throughout, animated by squash and warp-in scale
      ctx!.font = `${ALIEN}px sans-serif`
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      const squash = stepPhase === 0 ? 1 : 0.88
      for (const a of aliens) {
        if (!a.alive) continue
        const warp = a.warpAt ? Math.min(1, (now - a.warpAt) / WARP_MS) : 1
        const cx = alienX(a) + ALIEN / 2
        const cy = alienY(a) + ALIEN / 2
        ctx!.save()
        ctx!.translate(cx, cy)
        // Warping in: overshoot slightly then settle, fading up from nothing.
        const pop = warp < 1 ? 0.3 + 0.85 * warp + Math.sin(warp * Math.PI) * 0.25 : 1
        ctx!.scale(pop, pop * squash)
        ctx!.globalAlpha = warp
        ctx!.fillText('👾', 0, 0)
        ctx!.restore()
      }
      ctx!.globalAlpha = 1

      // bullets
      ctx!.fillStyle = '#8affc1'
      for (const b of bullets) {
        b.y -= BULLET_SPEED
        ctx!.fillRect(b.x - 1.5, b.y, 3, 12)
        for (const a of aliens) {
          if (!a.alive) continue
          const ax = alienX(a)
          const ay = alienY(a)
          if (b.x > ax && b.x < ax + ALIEN && b.y > ay && b.y < ay + ALIEN) {
            const points = ROW_POINTS[a.row] ?? 10
            a.alive = false
            a.deadAt = now
            a.warpAt = 0
            b.y = -100
            bankScore(points)
            booms.push({ x: ax + ALIEN / 2, y: ay + ALIEN / 2, t: now, points })
            break
          }
        }
      }
      bullets = bullets.filter((b) => b.y > -20)

      // explosions, with the points earned floating up out of them
      for (const boom of booms) {
        const age = (now - boom.t) / 620
        if (age > 1) continue
        ctx!.globalAlpha = 1 - age
        ctx!.font = `${ALIEN * (1 + Math.min(age, 0.4))}px sans-serif`
        ctx!.textAlign = 'center'
        ctx!.textBaseline = 'middle'
        ctx!.fillStyle = '#8affc1'
        ctx!.fillText('💥', boom.x, boom.y)
        ctx!.font = 'bold 13px ui-monospace, "SF Mono", monospace'
        ctx!.fillText(`+${boom.points}`, boom.x, boom.y - 20 - age * 22)
      }
      ctx!.globalAlpha = 1
      booms = booms.filter((boom) => now - boom.t < 620)

      // cannon
      const cx = cannonX()
      const cy = cannonY()
      ctx!.fillStyle = '#5eead4'
      ctx!.beginPath()
      ctx!.moveTo(cx, cy - 14)
      ctx!.lineTo(cx - 16, cy + 8)
      ctx!.lineTo(cx + 16, cy + 8)
      ctx!.closePath()
      ctx!.fill()
      ctx!.fillRect(cx - 3, cy - 20, 6, 8)

      drawHud()

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousemove', onMove)
    window.addEventListener('mousedown', onDown)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousemove', onMove)
      window.removeEventListener('mousedown', onDown)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const spaceinvaders: Gradient = {
  id: 'spaceinvaders',
  name: 'Space Invaders 👾',
  stops: ['#05010f', '#0b1030'],
  contrast: '#8affc1',
  kind: 'effect',
  decoration: 'spaceinvaders',
  unlockedBy: 'games-1h',
  backgroundCss: 'radial-gradient(circle at 50% 20%, #10123a 0%, #05010f 70%)',
  cardTint: '#e2e6f5',
  Decoration: SpaceInvadersDecoration
}
