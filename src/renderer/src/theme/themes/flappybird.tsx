import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'
import { isBackgroundEvent } from './backgroundInput'

// A Flappy Bird scene behind the app that plays itself until you want it.
//
// On autopilot the bird aims for the middle of the next gap, flapping whenever
// its predicted position would put it below that line — so the theme is alive
// without anyone touching it. Click anywhere and you take the controls (that
// same click is your first flap). Crash into a pipe or the ground and the
// autopilot picks the run back up.
const GRAVITY = 0.5
const FLAP = -8.5
const PIPE_GAP = 200
const PIPE_W = 60
const PIPE_SPACING = 340
const SCROLL = 2.4
const BIRD_X_FRAC = 0.32
// Autopilot aim point inside the gap, as a fraction from the gap's top edge,
// and how far ahead it projects the bird's path before deciding to flap.
//
// AIM_FRAC is deliberately well BELOW the gap's centre. One flap adds ~72px of
// rise (FLAP² / 2·GRAVITY), so the bird always settles in a sawtooth *above*
// whatever line it aims at — roughly 50px above at the flap point and 120px
// above at the apex. Aiming at the centre put that whole sawtooth into the top
// pipe, which is why the autopilot never cleared one. Aiming low centres the
// sawtooth in the gap instead.
const AIM_FRAC = 0.82
const LOOKAHEAD = 6
const CRASH_FLASH_MS = 420
const BEST_KEY = 'productivityhub.flappybird.best'
// The sidebar is an opaque 220px column, so HUD text starts clear of it.
const HUD_LEFT = 240

type Pipe = { x: number; gapY: number; scored: boolean }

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

function FlappyBirdDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let birdY = 0
    let vel = 0
    let rot = 0
    let pipes: Pipe[] = []
    let score = 0
    let best = readBest()
    let groundX = 0
    let wingPhase = 0
    // True while the bird is flying itself. Flipped off by a click, back on by
    // a crash.
    let auto = true
    let crashedAt = 0
    const groundH = 70

    function spawnPipe(x: number): Pipe {
      const margin = 90
      const gapY = margin + Math.random() * (height - groundH - PIPE_GAP - margin * 2)
      return { x, gapY, scored: false }
    }

    function reset(): void {
      birdY = height / 2
      vel = 0
      score = 0
      pipes = []
      let x = width + 120
      for (let i = 0; i < 4; i++) {
        pipes.push(spawnPipe(x))
        x += PIPE_SPACING
      }
    }

    // A crash always hands the bird back to the autopilot, so the scene keeps
    // running whether or not anyone is watching.
    function crash(now: number): void {
      crashedAt = now
      auto = true
      reset()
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
      reset()
    }

    function flap(): void {
      vel = FLAP
    }

    // The bird, drawn rather than typed: the 🐤 emoji rendered as a flat,
    // oversized glyph whose look changed with the platform's emoji font, and it
    // couldn't wing-flap. This is a small sprite built from arcs — body, belly,
    // tail, a wing that beats on `wingPhase`, eye and beak.
    function drawBird(x: number, y: number, angle: number): void {
      const r = 13 // body radius
      ctx!.save()
      ctx!.translate(x, y)
      ctx!.rotate(angle)

      // tail, tucked behind the body
      ctx!.fillStyle = '#e8a72c'
      ctx!.beginPath()
      ctx!.moveTo(-r * 0.6, -r * 0.1)
      ctx!.lineTo(-r * 1.5, -r * 0.5)
      ctx!.lineTo(-r * 1.45, r * 0.35)
      ctx!.closePath()
      ctx!.fill()

      // body
      ctx!.fillStyle = '#ffd23f'
      ctx!.beginPath()
      ctx!.ellipse(0, 0, r * 1.12, r, 0, 0, Math.PI * 2)
      ctx!.fill()
      // paler belly
      ctx!.fillStyle = '#fff1b8'
      ctx!.beginPath()
      ctx!.ellipse(r * 0.1, r * 0.34, r * 0.72, r * 0.46, 0, 0, Math.PI * 2)
      ctx!.fill()

      // wing — sweeps from up-and-back to down-and-forward as it beats
      const beat = Math.sin(wingPhase)
      ctx!.save()
      ctx!.translate(-r * 0.15, r * 0.02)
      ctx!.rotate(beat * 0.85)
      ctx!.fillStyle = '#f0a92b'
      ctx!.beginPath()
      ctx!.ellipse(-r * 0.28, 0, r * 0.66, r * 0.4, 0, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = 'rgba(255,255,255,0.25)'
      ctx!.beginPath()
      ctx!.ellipse(-r * 0.34, -r * 0.08, r * 0.44, r * 0.2, 0, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.restore()

      // eye
      ctx!.fillStyle = '#ffffff'
      ctx!.beginPath()
      ctx!.arc(r * 0.52, -r * 0.3, r * 0.34, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = '#20242b'
      ctx!.beginPath()
      ctx!.arc(r * 0.63, -r * 0.3, r * 0.15, 0, Math.PI * 2)
      ctx!.fill()

      // beak
      ctx!.fillStyle = '#f4762a'
      ctx!.beginPath()
      ctx!.moveTo(r * 0.86, -r * 0.06)
      ctx!.lineTo(r * 1.62, r * 0.12)
      ctx!.lineTo(r * 0.86, r * 0.34)
      ctx!.closePath()
      ctx!.fill()

      ctx!.restore()
    }

    function onDown(e: MouseEvent): void {
      // Only a click on the wallpaper itself takes the controls — pressing a
      // button or card in the app must not yank the bird off autopilot.
      if (!isBackgroundEvent(e)) return
      // The click that takes over is also the first flap.
      auto = false
      flap()
    }

    // Aim for the middle of the next gap the bird hasn't cleared yet, and flap
    // when the projected path would drop below it. Projecting instead of
    // reacting to the current position is what stops it from stuttering along
    // the bottom lip of the gap.
    function autopilot(birdX: number): void {
      let target = height * 0.45
      let nearest = Infinity
      for (const p of pipes) {
        const edge = p.x + PIPE_W
        if (edge < birdX - 10) continue
        const dist = p.x - birdX
        if (dist < nearest) {
          nearest = dist
          target = p.gapY + PIPE_GAP * AIM_FRAC
        }
      }
      // Never let it scrape the floor or ceiling while lining up a gap.
      target = Math.min(target, height - groundH - 80)
      target = Math.max(target, 60)
      const predicted = birdY + vel * LOOKAHEAD
      if (predicted > target && vel > -4) flap()
    }

    function drawHud(now: number): void {
      ctx!.textBaseline = 'alphabetic'
      // score, big and centered in the content area like the original
      const midX = (HUD_LEFT + width) / 2
      ctx!.textAlign = 'center'
      ctx!.font = 'bold 34px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255,255,255,0.9)'
      ctx!.fillText(String(score), midX, 58)

      ctx!.font = 'bold 12px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(13, 59, 46, 0.6)'
      ctx!.fillText(`BEST ${best}`, midX, 78)

      // A badge saying who's flying — and how to take over.
      ctx!.textAlign = 'left'
      ctx!.font = 'bold 12px ui-monospace, "SF Mono", monospace'
      if (auto) {
        const pulse = 0.5 + 0.3 * Math.sin(now / 400)
        ctx!.fillStyle = `rgba(13, 59, 46, ${pulse})`
        ctx!.fillText('◉ AUTOPILOT — click to take over', HUD_LEFT, 34)
      } else {
        ctx!.fillStyle = 'rgba(13, 59, 46, 0.7)'
        ctx!.fillText('◉ MANUAL — click to flap', HUD_LEFT, 34)
      }

      // A quick white flash on impact so a crash reads as an event.
      if (crashedAt && now - crashedAt < CRASH_FLASH_MS) {
        ctx!.fillStyle = `rgba(255, 255, 255, ${0.28 * (1 - (now - crashedAt) / CRASH_FLASH_MS)})`
        ctx!.fillRect(0, 0, width, height)
      }
    }

    function tick(now: number): void {
      ctx!.clearRect(0, 0, width, height)
      const birdX = width * BIRD_X_FRAC

      if (auto) autopilot(birdX)

      // pipes
      ctx!.fillStyle = '#5bbf3a'
      ctx!.strokeStyle = 'rgba(0,0,0,0.15)'
      ctx!.lineWidth = 3
      let crashed = false
      for (const p of pipes) {
        p.x -= SCROLL
        const topH = p.gapY
        const botY = p.gapY + PIPE_GAP
        ctx!.fillRect(p.x, 0, PIPE_W, topH)
        ctx!.fillRect(p.x, topH - 22, PIPE_W + 8, 22) // lip
        ctx!.fillRect(p.x, botY, PIPE_W, height - groundH - botY)
        ctx!.fillRect(p.x - 4, botY, PIPE_W + 8, 22) // lip
        // collision
        if (birdX + 14 > p.x && birdX - 14 < p.x + PIPE_W && (birdY - 12 < topH || birdY + 12 > botY)) {
          crashed = true
        }
        if (!p.scored && p.x + PIPE_W < birdX) {
          p.scored = true
          score += 1
          // Track the record live rather than only on crash, so a long clean
          // run doesn't sit next to "BEST 0".
          if (score > best) {
            best = score
            writeBest(best)
          }
        }
      }
      pipes = pipes.filter((p) => p.x > -PIPE_W - 12)
      const last = pipes[pipes.length - 1]
      if (last && last.x < width - PIPE_SPACING) pipes.push(spawnPipe(last.x + PIPE_SPACING))

      // bird physics
      vel += GRAVITY
      birdY += vel
      rot = Math.max(-0.5, Math.min(1.2, vel / 12))
      if (birdY > height - groundH - 12) crashed = true
      if (birdY < 12) {
        birdY = 12
        vel = 0
      }
      // Resolve the crash once, after physics — a single reset per frame no
      // matter how many pipes reported a hit.
      if (crashed) crash(now)

      // bird (drawn, rotated with velocity)
      wingPhase += vel < 0 ? 0.55 : 0.22
      drawBird(birdX, birdY, rot)

      // scrolling ground
      groundX = (groundX - SCROLL) % 24
      ctx!.fillStyle = '#ded894'
      ctx!.fillRect(0, height - groundH, width, groundH)
      ctx!.fillStyle = '#c8bf6e'
      for (let x = groundX; x < width; x += 24) ctx!.fillRect(x, height - groundH, 12, groundH)
      ctx!.fillStyle = '#77c043'
      ctx!.fillRect(0, height - groundH, width, 10)

      drawHud(now)

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousedown', onDown)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousedown', onDown)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const flappybird: Gradient = {
  id: 'flappybird',
  name: 'Flappy Bird 🐤',
  stops: ['#4ec0ca', '#ded894'],
  contrast: '#0d3b2e',
  kind: 'effect',
  decoration: 'flappybird',
  unlockedBy: 'games-10h',
  backgroundCss: 'linear-gradient(180deg, #4ec0ca 0%, #7ad0d6 70%, #ded894 100%)',
  cardTint: '#e6f6f2',
  Decoration: FlappyBirdDecoration
}
