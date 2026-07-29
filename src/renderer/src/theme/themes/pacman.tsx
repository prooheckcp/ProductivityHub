import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'
import { isBackgroundEvent } from './backgroundInput'

// A playable Pac-Man-flavored scene behind the app: Pac-Man chases your mouse
// cursor around the screen gobbling the pellet grid, while four ghosts wander
// and loosely home in on him.
//
// Eat a big power pellet and the ghosts turn blue and bolt — catch them for
// escalating points (200 → 400 → 800 → 1600) and they drift home as a pair of
// eyes before reforming. Let a ghost touch you while it's *not* blue and you
// die: the score resets to zero and the whole pellet grid comes back. Eaten
// pellets also refill on their own after a while, so the maze never runs dry.
const PELLET_GAP = 46
const PAC_R = 14
const PAC_SPEED = 0.14 // easing toward the cursor
const GHOST_R = 14
const GHOST_COLORS = ['#ff5252', '#ff9edb', '#66e0ff', '#ffb852']
const FRIGHT_BLUE = '#2b3bd6'

const PELLET_POINTS = 10
const POWER_POINTS = 50
// Classic escalating ghost chain within a single power-pellet window.
const GHOST_POINTS = [200, 400, 800, 1600]

const FRIGHT_MS = 7000
const FRIGHT_FLASH_MS = 1800 // tail end of fright mode, ghosts flicker white
const PELLET_RESPAWN_MS = 9000
const GHOST_REVIVE_MS = 3600
const DEATH_MS = 950
const SPAWN_GRACE_MS = 1300 // brief invulnerability after respawning
// With no cursor to follow, Pac-Man would park in the middle of the screen and
// be eaten on a loop. After this much cursor silence he plays himself.
const IDLE_TAKEOVER_MS = 2200
const FLEE_RADIUS = 210 // how close a hunting ghost has to be to trigger a run
const HUNT_RADIUS = 300 // how far he'll go out of his way to eat a blue ghost
const PAC_MAX_STEP = 6.6 // px/frame cap, so he outruns ghosts without teleporting

const BEST_KEY = 'productivityhub.pacman.best'
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
const HUD_LEFT = 240

type Pellet = { x: number; y: number; big: boolean; eaten: boolean; eatenAt: number; bornAt: number }
type GhostState = 'chase' | 'fright' | 'eaten'
type Ghost = {
  x: number
  y: number
  vx: number
  vy: number
  color: string
  homeX: number
  homeY: number
  state: GhostState
  stateAt: number
}
type Popup = { x: number; y: number; text: string; t: number }

function readBest(): number {
  try {
    return Number(window.localStorage.getItem(BEST_KEY)) || 0
  } catch {
    return 0
  }
}

function writeBest(value: number): void {
  try {
    window.localStorage.setItem(BEST_KEY, String(value))
  } catch {
    // A decorative best score isn't worth surfacing a storage failure for.
  }
}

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
    let popups: Popup[] = []
    const pac = { x: 0, y: 0, dir: 0 }
    const mouse = { x: -1, y: -1 }

    let score = 0
    let best = readBest()
    let frightUntil = 0 // timestamp when the current power-pellet window ends
    let ghostChain = 0 // ghosts eaten during this window
    let deadAt = 0 // timestamp of death, 0 while alive
    let spawnedAt = 0 // timestamp of the last (re)spawn, for the grace window
    let lastMoveAt = 0 // timestamp of the last cursor move, for the idle takeover
    let idle = true // true while Pac-Man is playing himself

    function buildPellets(): void {
      pellets = []
      for (let x = PELLET_GAP; x < width - 10; x += PELLET_GAP) {
        for (let y = PELLET_GAP; y < height - 10; y += PELLET_GAP) {
          // Scatter the power pellets with a hash of the grid cell. A modulo of
          // (col + row) lines them all up on a perfect diagonal, which reads as
          // a rendering artifact rather than a maze.
          const gx = Math.round(x / PELLET_GAP)
          const gy = Math.round(y / PELLET_GAP)
          const h = Math.sin(gx * 12.9898 + gy * 78.233) * 43758.5453
          // Sparse on purpose: a full screen of power pellets meant fright mode
          // was permanently up, which is both easy and visually noisy.
          const big = h - Math.floor(h) < 0.012
          pellets.push({ x, y, big, eaten: false, eatenAt: 0, bornAt: 0 })
        }
      }
    }

    function placeGhosts(now: number): void {
      // One home per quadrant rather than four points on a single row — a
      // clustered ghost house means every revived ghost reappears in the same
      // spot, which bunches them into an unreadable pile.
      const homes: [number, number][] = [
        [width * 0.22, height * 0.26],
        [width * 0.78, height * 0.26],
        [width * 0.22, height * 0.74],
        [width * 0.78, height * 0.74]
      ]
      ghosts = GHOST_COLORS.map((color, i) => {
        const [hx, hy] = homes[i]
        return {
          x: hx,
          y: hy,
          vx: (Math.random() - 0.5) * 3,
          vy: (Math.random() - 0.5) * 3,
          color,
          homeX: hx,
          homeY: hy,
          state: 'chase' as GhostState,
          stateAt: now
        }
      })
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
      placeGhosts(performance.now())
      spawnedAt = performance.now()
    }

    function onMove(e: MouseEvent): void {
      // Steering is by cursor position here, so the pointer only counts while
      // it's over the wallpaper. Dragging across a card or the sidebar leaves
      // Pac-Man where he was and hands him back to the autopilot.
      if (!isBackgroundEvent(e)) return
      mouse.x = e.clientX
      mouse.y = e.clientY
      lastMoveAt = performance.now()
    }

    // Where Pac-Man steers when nobody's driving: eat a blue ghost if one is
    // worth chasing, bolt if a hunting ghost is breathing down his neck,
    // otherwise head for the most attractive pellet that isn't next to a ghost.
    function idleTarget(now: number): { x: number; y: number } {
      let threat: Ghost | null = null
      let threatDist = Infinity
      let prey: Ghost | null = null
      let preyDist = Infinity
      for (const g of ghosts) {
        const d = Math.hypot(g.x - pac.x, g.y - pac.y)
        if (g.state === 'chase') {
          if (d < threatDist) {
            threatDist = d
            threat = g
          }
        } else if (g.state === 'fright' && d < preyDist) {
          preyDist = d
          prey = g
        }
      }

      // A frightened ghost in range is worth more than any pellet.
      if (prey && preyDist < HUNT_RADIUS && now < frightUntil) return { x: prey.x, y: prey.y }

      let bx = width / 2
      let by = height / 2
      let bestCost = Infinity
      for (const p of pellets) {
        if (p.eaten) continue
        // Power pellets are worth a detour; pellets sitting near a hunting
        // ghost are penalised so he doesn't walk straight into one.
        let cost = Math.hypot(p.x - pac.x, p.y - pac.y) * (p.big ? 0.4 : 1)
        if (threat) {
          const dg = Math.hypot(p.x - threat.x, p.y - threat.y)
          if (dg < 140) cost += (140 - dg) * 3.5
        }
        if (cost < bestCost) {
          bestCost = cost
          bx = p.x
          by = p.y
        }
      }

      if (threat && threatDist < FLEE_RADIUS) {
        // Run: mostly straight away from the ghost, still biased toward food.
        const ax = pac.x - threat.x
        const ay = pac.y - threat.y
        const al = Math.hypot(ax, ay) || 1
        bx = pac.x + (ax / al) * 300 + (bx - pac.x) * 0.25
        by = pac.y + (ay / al) * 300 + (by - pac.y) * 0.25
      }
      return {
        x: Math.max(PAC_R, Math.min(width - PAC_R, bx)),
        y: Math.max(PAC_R, Math.min(height - PAC_R, by))
      }
    }

    function bank(points: number, x: number, y: number, label?: string): void {
      score += points
      if (score > best) {
        best = score
        writeBest(best)
      }
      popups.push({ x, y, text: label ?? `+${points}`, t: performance.now() })
    }

    // Death wipes the run: the score goes back to zero and every pellet is
    // restored, so a careless run genuinely costs you the maze.
    function die(now: number): void {
      deadAt = now
      frightUntil = 0
      ghostChain = 0
    }

    function respawn(now: number): void {
      deadAt = 0
      score = 0
      for (const p of pellets) {
        p.eaten = false
        p.eatenAt = 0
        p.bornAt = now
      }
      pac.x = width / 2
      pac.y = height / 2
      mouse.x = -1
      mouse.y = -1
      placeGhosts(now)
      spawnedAt = now
      popups = []
    }

    function drawGhost(g: Ghost, now: number, flashing: boolean): void {
      const r = GHOST_R
      const bottom = g.y + r - 2

      if (g.state !== 'eaten') {
        // Body: dome plus a wavy skirt. Blue while frightened, flickering white
        // as the power pellet runs out.
        const body = g.state === 'fright' ? (flashing && Math.floor(now / 150) % 2 === 0 ? '#f2f4ff' : FRIGHT_BLUE) : g.color
        ctx!.fillStyle = body
        ctx!.beginPath()
        ctx!.arc(g.x, g.y - 2, r, Math.PI, 0)
        ctx!.lineTo(g.x + r, bottom)
        for (let i = 0; i < 3; i++) {
          const step = (r * 2) / 3
          ctx!.lineTo(g.x + r - step * i - step / 2, bottom - 5 * (Math.sin(now / 160 + i) > 0 ? 1 : 0.3))
          ctx!.lineTo(g.x + r - step * (i + 1), bottom)
        }
        ctx!.closePath()
        ctx!.fill()
      }

      if (g.state === 'fright') {
        // Scared face: flat white eyes and a zig-zag mouth.
        ctx!.fillStyle = '#f2f4ff'
        ctx!.beginPath()
        ctx!.arc(g.x - 5, g.y - 5, 3, 0, Math.PI * 2)
        ctx!.arc(g.x + 5, g.y - 5, 3, 0, Math.PI * 2)
        ctx!.fill()
        ctx!.strokeStyle = '#f2f4ff'
        ctx!.lineWidth = 1.6
        ctx!.beginPath()
        for (let i = 0; i <= 4; i++) {
          const zx = g.x - 7 + i * 3.5
          const zy = g.y + 4 + (i % 2 === 0 ? 0 : 3)
          if (i === 0) ctx!.moveTo(zx, zy)
          else ctx!.lineTo(zx, zy)
        }
        ctx!.stroke()
        return
      }

      // Eyes — for a live ghost these look where it's heading; a devoured
      // ghost is nothing *but* eyes, floating back to its corner.
      const len = Math.hypot(g.vx, g.vy) || 1
      const lookX = (g.vx / len) * 2
      const lookY = (g.vy / len) * 2
      ctx!.fillStyle = '#fff'
      ctx!.beginPath()
      ctx!.arc(g.x - 5, g.y - 4, 4, 0, Math.PI * 2)
      ctx!.arc(g.x + 5, g.y - 4, 4, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = '#22267b'
      ctx!.beginPath()
      ctx!.arc(g.x - 5 + lookX, g.y - 4 + lookY, 2, 0, Math.PI * 2)
      ctx!.arc(g.x + 5 + lookX, g.y - 4 + lookY, 2, 0, Math.PI * 2)
      ctx!.fill()
    }

    function drawHud(now: number): void {
      ctx!.textBaseline = 'alphabetic'
      ctx!.font = 'bold 13px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255, 225, 26, 0.55)'
      ctx!.textAlign = 'left'
      ctx!.fillText('SCORE', HUD_LEFT, 28)
      ctx!.textAlign = 'right'
      ctx!.fillText('BEST', width - 24, 28)

      ctx!.font = 'bold 22px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255, 225, 26, 0.9)'
      ctx!.textAlign = 'left'
      ctx!.fillText(String(score).padStart(5, '0'), HUD_LEFT, 52)
      ctx!.textAlign = 'right'
      ctx!.fillText(String(best).padStart(5, '0'), width - 24, 52)

      // Say who's driving, and how to take the wheel.
      ctx!.textAlign = 'left'
      ctx!.font = 'bold 11px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255, 225, 26, 0.45)'
      ctx!.fillText(idle ? '◉ AUTO — move the cursor to steer' : '◉ YOU', HUD_LEFT + 110, 28)

      // While a power pellet is active, a draining bar shows how long the
      // ghosts stay edible.
      const remaining = frightUntil - now
      if (remaining > 0) {
        const w = 150
        const t = Math.max(0, Math.min(1, remaining / FRIGHT_MS))
        ctx!.fillStyle = 'rgba(43, 59, 214, 0.35)'
        ctx!.fillRect(HUD_LEFT, 62, w, 5)
        ctx!.fillStyle = 'rgba(120, 170, 255, 0.9)'
        ctx!.fillRect(HUD_LEFT, 62, w * t, 5)
      }

      if (deadAt) {
        ctx!.textAlign = 'center'
        ctx!.font = 'bold 20px ui-monospace, "SF Mono", monospace'
        ctx!.fillStyle = 'rgba(255, 120, 120, 0.85)'
        ctx!.fillText('GAME OVER', (HUD_LEFT + width) / 2, height * 0.5)
      }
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

      // pellets — eaten ones quietly fade back in after a while, so the maze
      // refills continuously instead of only on a full clear
      for (const p of pellets) {
        if (p.eaten) {
          if (now - p.eatenAt > PELLET_RESPAWN_MS) {
            p.eaten = false
            p.eatenAt = 0
            p.bornAt = now
          } else {
            continue
          }
        }
        // A pellet that just came back pops in rather than blinking on.
        const age = p.bornAt ? Math.min(1, (now - p.bornAt) / 250) : 1
        ctx!.fillStyle = p.big ? '#ffe4a3' : '#ffd98a'
        ctx!.beginPath()
        ctx!.arc(p.x, p.y, (p.big ? 5 + Math.sin(now / 200) : 2) * age, 0, Math.PI * 2)
        ctx!.fill()
      }

      // Pac stays put through the death animation, then the run restarts.
      if (deadAt) {
        if (now - deadAt > DEATH_MS) respawn(now)
      } else {
        // The cursor drives whenever it's being moved; go idle after a pause.
        const autoplay = mouse.x < 0 || now - lastMoveAt > IDLE_TAKEOVER_MS
        const aim = autoplay ? idleTarget(now) : { x: mouse.x, y: mouse.y }
        const dx = aim.x - pac.x
        const dy = aim.y - pac.y
        if (Math.hypot(dx, dy) > 2) pac.dir = Math.atan2(dy, dx)
        // Ease toward the target, but capped — uncapped easing over a long
        // flee vector would snap him across the screen.
        let sx = dx * PAC_SPEED
        let sy = dy * PAC_SPEED
        const sl = Math.hypot(sx, sy)
        if (sl > PAC_MAX_STEP) {
          sx = (sx / sl) * PAC_MAX_STEP
          sy = (sy / sl) * PAC_MAX_STEP
        }
        pac.x += sx
        pac.y += sy
        idle = autoplay

        // eat pellets
        for (const p of pellets) {
          if (p.eaten || Math.hypot(p.x - pac.x, p.y - pac.y) >= PAC_R + 2) continue
          p.eaten = true
          p.eatenAt = now
          if (p.big) {
            bank(POWER_POINTS, p.x, p.y)
            frightUntil = now + FRIGHT_MS
            ghostChain = 0
            // Everything that's still on the board turns and runs.
            for (const g of ghosts) {
              if (g.state === 'chase') {
                g.state = 'fright'
                g.stateAt = now
                g.vx *= -1
                g.vy *= -1
              }
            }
          } else {
            score += PELLET_POINTS
            if (score > best) {
              best = score
              writeBest(best)
            }
          }
        }
      }

      // Read fright state *after* the eating pass, so a power pellet swallowed
      // this frame isn't cancelled by a flag captured before it fired.
      const frightened = now < frightUntil
      const flashing = frightened && frightUntil - now < FRIGHT_FLASH_MS

      // Fright expired: anything still blue goes back on the hunt.
      if (!frightened) {
        for (const g of ghosts) {
          if (g.state === 'fright') {
            g.state = 'chase'
            g.stateAt = now
          }
        }
        ghostChain = 0
      }

      // ghosts wander + loosely home; frightened ones flee, devoured ones make
      // for their corner and reform there
      for (const g of ghosts) {
        if (g.state === 'eaten') {
          const dx = g.homeX - g.x
          const dy = g.homeY - g.y
          const d = Math.hypot(dx, dy) || 1
          g.vx = (dx / d) * 6
          g.vy = (dy / d) * 6
          g.x += g.vx
          g.y += g.vy
          if (d < 12 || now - g.stateAt > GHOST_REVIVE_MS) {
            g.x = g.homeX
            g.y = g.homeY
            // A revived ghost ALWAYS comes back hunting, never edible again —
            // even if the power pellet is still running. Reviving it as
            // frightened let Pac-Man camp the ghost house and re-eat the same
            // ghost every few frames for 1600 a pop, which ran the score into
            // the hundreds of thousands.
            g.state = 'chase'
            g.stateAt = now
            g.vx = (Math.random() - 0.5) * 3
            g.vy = (Math.random() - 0.5) * 3
          }
        } else {
          // Frightened ghosts get the same homing term with the sign flipped,
          // so they actively put distance between themselves and Pac-Man.
          const pull = g.state === 'fright' ? -0.0007 : 0.0006
          g.vx += (pac.x - g.x) * pull + (Math.random() - 0.5) * 0.3
          g.vy += (pac.y - g.y) * pull + (Math.random() - 0.5) * 0.3
          // A pure "run from Pac-Man" force parks frightened ghosts in whatever
          // corner is furthest away, where they're trivially cornered. A weak
          // pull back toward centre keeps them circulating.
          if (g.state === 'fright') {
            g.vx += (width / 2 - g.x) * 0.00025
            g.vy += (height / 2 - g.y) * 0.00025
          }
          const sp = Math.hypot(g.vx, g.vy)
          const max = g.state === 'fright' ? 1.7 : 2.6
          if (sp > max) {
            g.vx = (g.vx / sp) * max
            g.vy = (g.vy / sp) * max
          }
          g.x += g.vx
          g.y += g.vy
          if (g.x < GHOST_R || g.x > width - GHOST_R) g.vx *= -1
          if (g.y < GHOST_R || g.y > height - GHOST_R) g.vy *= -1
          g.x = Math.max(GHOST_R, Math.min(width - GHOST_R, g.x))
          g.y = Math.max(GHOST_R, Math.min(height - GHOST_R, g.y))

          // contact
          if (!deadAt && Math.hypot(g.x - pac.x, g.y - pac.y) < PAC_R + GHOST_R - 6) {
            if (g.state === 'fright') {
              const points = GHOST_POINTS[Math.min(ghostChain, GHOST_POINTS.length - 1)]
              ghostChain += 1
              bank(points, g.x, g.y)
              g.state = 'eaten'
              g.stateAt = now
            } else if (now - spawnedAt > SPAWN_GRACE_MS) {
              die(now)
            }
          }
        }
        drawGhost(g, now, flashing)
      }

      // pac-man — animated mouth while alive, the classic closing wedge on death
      if (deadAt) {
        const t = Math.min(1, (now - deadAt) / DEATH_MS)
        const open = t * Math.PI
        ctx!.globalAlpha = 1 - t * 0.7
        ctx!.fillStyle = '#ffe11a'
        ctx!.beginPath()
        ctx!.moveTo(pac.x, pac.y)
        ctx!.arc(pac.x, pac.y, PAC_R * (1 - t * 0.25), -Math.PI / 2 + open, -Math.PI / 2 - open + Math.PI * 2)
        ctx!.closePath()
        ctx!.fill()
        ctx!.globalAlpha = 1
      } else {
        const mouth = (Math.sin(now / 90) * 0.5 + 0.5) * 0.32 + 0.04
        // Blink through the post-respawn grace window so the invulnerability
        // is visible rather than mysterious.
        const grace = now - spawnedAt < SPAWN_GRACE_MS
        ctx!.globalAlpha = grace && Math.floor(now / 120) % 2 === 0 ? 0.45 : 1
        ctx!.fillStyle = '#ffe11a'
        ctx!.beginPath()
        ctx!.moveTo(pac.x, pac.y)
        ctx!.arc(pac.x, pac.y, PAC_R, pac.dir + mouth, pac.dir - mouth + Math.PI * 2)
        ctx!.closePath()
        ctx!.fill()
        ctx!.globalAlpha = 1
      }

      // floating score popups
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      ctx!.font = 'bold 14px ui-monospace, "SF Mono", monospace'
      for (const p of popups) {
        const age = (now - p.t) / 800
        if (age > 1) continue
        ctx!.globalAlpha = 1 - age
        ctx!.fillStyle = '#9fd8ff'
        ctx!.fillText(p.text, p.x, p.y - 12 - age * 26)
      }
      ctx!.globalAlpha = 1
      popups = popups.filter((p) => now - p.t < 800)

      drawHud(now)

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
