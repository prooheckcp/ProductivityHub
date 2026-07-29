import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A playable Pac-Man-flavored scene behind the app: Pac-Man chases your mouse
// cursor around the screen, gobbling the pellet grid, while four ghosts wander
// and loosely home in on him. Eat every pellet and the maze refills.
const PELLET_GAP = 46
const PAC_R = 14
const PAC_SPEED = 0.14 // easing toward the cursor
const GHOST_COLORS = ['#ff5252', '#ff9edb', '#66e0ff', '#ffb852']

type Pellet = { x: number; y: number; big: boolean; eaten: boolean }
type Ghost = { x: number; y: number; vx: number; vy: number; color: string }

function PacmanDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let pellets: Pellet[] = []
    let ghosts: Ghost[] = []
    const pac = { x: 0, y: 0, dir: 0 }
    const mouse = { x: -1, y: -1 }

    function buildPellets(): void {
      pellets = []
      for (let x = PELLET_GAP; x < width - 10; x += PELLET_GAP) {
        for (let y = PELLET_GAP; y < height - 10; y += PELLET_GAP) {
          const big = (Math.round(x / PELLET_GAP) + Math.round(y / PELLET_GAP)) % 17 === 0
          pellets.push({ x, y, big, eaten: false })
        }
      }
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
      pac.x = width / 2
      pac.y = height / 2
      buildPellets()
      ghosts = GHOST_COLORS.map((color, i) => ({
        x: (width * (i + 1)) / 5,
        y: height / 3,
        vx: (Math.random() - 0.5) * 3,
        vy: (Math.random() - 0.5) * 3,
        color
      }))
    }

    function onMove(e: MouseEvent): void {
      mouse.x = e.clientX
      mouse.y = e.clientY
    }

    function drawGhost(g: Ghost, now: number): void {
      const r = 14
      ctx!.fillStyle = g.color
      ctx!.beginPath()
      ctx!.arc(g.x, g.y - 2, r, Math.PI, 0)
      const bottom = g.y + r - 2
      ctx!.lineTo(g.x + r, bottom)
      // wavy skirt
      for (let i = 0; i < 3; i++) {
        const step = (r * 2) / 3
        ctx!.lineTo(g.x + r - step * i - step / 2, bottom - 5 * (Math.sin(now / 160 + i) > 0 ? 1 : 0.3))
        ctx!.lineTo(g.x + r - step * (i + 1), bottom)
      }
      ctx!.closePath()
      ctx!.fill()
      // eyes
      ctx!.fillStyle = '#fff'
      ctx!.beginPath()
      ctx!.arc(g.x - 5, g.y - 4, 4, 0, Math.PI * 2)
      ctx!.arc(g.x + 5, g.y - 4, 4, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = '#22267b'
      ctx!.beginPath()
      ctx!.arc(g.x - 4, g.y - 3, 2, 0, Math.PI * 2)
      ctx!.arc(g.x + 6, g.y - 3, 2, 0, Math.PI * 2)
      ctx!.fill()
    }

    function tick(now: number): void {
      ctx!.clearRect(0, 0, width, height)

      // faint maze grid for flavor
      ctx!.strokeStyle = 'rgba(80,110,255,0.10)'
      ctx!.lineWidth = 1
      for (let x = PELLET_GAP; x < width; x += PELLET_GAP) {
        ctx!.beginPath()
        ctx!.moveTo(x, 0)
        ctx!.lineTo(x, height)
        ctx!.stroke()
      }
      for (let y = PELLET_GAP; y < height; y += PELLET_GAP) {
        ctx!.beginPath()
        ctx!.moveTo(0, y)
        ctx!.lineTo(width, y)
        ctx!.stroke()
      }

      // pellets
      ctx!.fillStyle = '#ffd98a'
      let remaining = 0
      for (const p of pellets) {
        if (p.eaten) continue
        remaining++
        ctx!.beginPath()
        ctx!.arc(p.x, p.y, p.big ? 5 + Math.sin(now / 200) : 2, 0, Math.PI * 2)
        ctx!.fill()
      }
      if (remaining === 0) buildPellets()

      // pac moves toward the cursor
      const tx = mouse.x < 0 ? width / 2 : mouse.x
      const ty = mouse.y < 0 ? height / 2 : mouse.y
      const dx = tx - pac.x
      const dy = ty - pac.y
      if (Math.hypot(dx, dy) > 2) pac.dir = Math.atan2(dy, dx)
      pac.x += dx * PAC_SPEED
      pac.y += dy * PAC_SPEED

      // eat pellets
      for (const p of pellets) {
        if (!p.eaten && Math.hypot(p.x - pac.x, p.y - pac.y) < PAC_R + 2) p.eaten = true
      }

      // ghosts wander + loosely home
      for (const g of ghosts) {
        g.vx += (pac.x - g.x) * 0.0006 + (Math.random() - 0.5) * 0.3
        g.vy += (pac.y - g.y) * 0.0006 + (Math.random() - 0.5) * 0.3
        const sp = Math.hypot(g.vx, g.vy)
        const max = 2.6
        if (sp > max) {
          g.vx = (g.vx / sp) * max
          g.vy = (g.vy / sp) * max
        }
        g.x += g.vx
        g.y += g.vy
        if (g.x < 14 || g.x > width - 14) g.vx *= -1
        if (g.y < 14 || g.y > height - 14) g.vy *= -1
        g.x = Math.max(14, Math.min(width - 14, g.x))
        g.y = Math.max(14, Math.min(height - 14, g.y))
        drawGhost(g, now)
      }

      // pac-man with animated mouth
      const mouth = (Math.sin(now / 90) * 0.5 + 0.5) * 0.32 + 0.04
      ctx!.fillStyle = '#ffe11a'
      ctx!.beginPath()
      ctx!.moveTo(pac.x, pac.y)
      ctx!.arc(pac.x, pac.y, PAC_R, pac.dir + mouth, pac.dir - mouth + Math.PI * 2)
      ctx!.closePath()
      ctx!.fill()

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousemove', onMove)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousemove', onMove)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const pacman: Gradient = {
  id: 'pacman',
  name: 'Pac-Man 🟡',
  stops: ['#05010f', '#141a4d'],
  contrast: '#ffe11a',
  kind: 'effect',
  decoration: 'pacman',
  unlockedBy: 'games-25h',
  backgroundCss: 'radial-gradient(circle at 50% 40%, #171f57 0%, #05010f 75%)',
  cardTint: '#e5e7f6',
  Decoration: PacmanDecoration
}
