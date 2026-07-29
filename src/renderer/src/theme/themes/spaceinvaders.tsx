import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A playable Space Invaders scene behind the app: move the cannon with your
// mouse (it tracks the pointer's X), click anywhere to fire an extra shot (it
// also auto-fires). Clear the fleet and a fresh wave drops in. Rendered on one
// canvas; input is read from window-level listeners so it works even though the
// decoration layer itself is click-through.
const COLS = 11
const ROWS = 4
const ALIEN = 26 // cell size
const GAP = 16
const BULLET_SPEED = 7
const AUTO_FIRE_MS = 650

type Alien = { col: number; row: number; alive: boolean }
type Bullet = { x: number; y: number }
type Boom = { x: number; y: number; t: number }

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
    const mouse = { x: -1 }
    const fleetLeft = (): number => (width - (COLS * (ALIEN + GAP) - GAP)) / 2

    function resetFleet(): void {
      aliens = []
      for (let r = 0; r < ROWS; r++) for (let c = 0; c < COLS; c++) aliens.push({ col: c, row: r, alive: true })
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

    function step(now: number): void {
      // March the fleet in discrete steps for that classic stutter.
      if (now - lastStep > 420) {
        lastStep = now
        offsetX += dir * 14
        const living = aliens.filter((a) => a.alive)
        const minX = Math.min(...living.map(alienX))
        const maxX = Math.max(...living.map((a) => alienX(a) + ALIEN))
        if (living.length && (maxX > width - 20 || minX < 20)) {
          dir *= -1
          offsetY += 18
        }
        if (living.length === 0 || living.some((a) => alienY(a) > height - 80)) resetFleet()
      }
      if (now - lastFire > AUTO_FIRE_MS) {
        lastFire = now
        fire()
      }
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

      // aliens (emoji for instant recognizability)
      ctx!.font = `${ALIEN}px sans-serif`
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      const wobble = Math.sin(now / 300) > 0 ? '👾' : '🛸'
      for (const a of aliens) {
        if (!a.alive) continue
        ctx!.fillText(wobble, alienX(a) + ALIEN / 2, alienY(a) + ALIEN / 2)
      }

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
            a.alive = false
            b.y = -100
            booms.push({ x: ax + ALIEN / 2, y: ay + ALIEN / 2, t: now })
          }
        }
      }
      bullets = bullets.filter((b) => b.y > -20)

      // explosions
      for (const boom of booms) {
        const age = (now - boom.t) / 320
        if (age > 1) continue
        ctx!.globalAlpha = 1 - age
        ctx!.font = `${ALIEN * (1 + age)}px sans-serif`
        ctx!.fillText('💥', boom.x, boom.y)
      }
      ctx!.globalAlpha = 1
      booms = booms.filter((boom) => now - boom.t < 320)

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
