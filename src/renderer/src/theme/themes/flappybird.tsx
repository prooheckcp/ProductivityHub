import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A playable Flappy Bird scene behind the app: click (anywhere) to flap. Pipes
// scroll in from the right; hit one (or the ground) and the bird respawns.
const GRAVITY = 0.5
const FLAP = -8.5
const PIPE_GAP = 200
const PIPE_W = 60
const PIPE_SPACING = 340
const SCROLL = 2.4
const BIRD_X_FRAC = 0.32

type Pipe = { x: number; gapY: number; scored: boolean }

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
    let groundX = 0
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

    function tick(): void {
      ctx!.clearRect(0, 0, width, height)
      const birdX = width * BIRD_X_FRAC

      // pipes
      ctx!.fillStyle = '#5bbf3a'
      ctx!.strokeStyle = 'rgba(0,0,0,0.15)'
      ctx!.lineWidth = 3
      for (const p of pipes) {
        p.x -= SCROLL
        const topH = p.gapY
        const botY = p.gapY + PIPE_GAP
        ctx!.fillRect(p.x, 0, PIPE_W, topH)
        ctx!.fillRect(p.x, topH - 22, PIPE_W + 8, 22) // lip
        ctx!.fillRect(p.x, botY, PIPE_W, height - groundH - botY)
        ctx!.fillRect(p.x - 4, botY, PIPE_W + 8, 22) // lip
        // collision
        if (
          birdX + 14 > p.x &&
          birdX - 14 < p.x + PIPE_W &&
          (birdY - 12 < topH || birdY + 12 > botY)
        ) {
          reset()
        }
        if (!p.scored && p.x + PIPE_W < birdX) {
          p.scored = true
          score += 1
        }
      }
      pipes = pipes.filter((p) => p.x > -PIPE_W - 12)
      const last = pipes[pipes.length - 1]
      if (last && last.x < width - PIPE_SPACING) pipes.push(spawnPipe(last.x + PIPE_SPACING))

      // bird physics
      vel += GRAVITY
      birdY += vel
      rot = Math.max(-0.5, Math.min(1.2, vel / 12))
      if (birdY > height - groundH - 12) reset()
      if (birdY < 12) {
        birdY = 12
        vel = 0
      }

      // bird (emoji, rotated with velocity)
      ctx!.save()
      ctx!.translate(birdX, birdY)
      ctx!.rotate(rot)
      ctx!.font = '30px sans-serif'
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      ctx!.fillText('🐤', 0, 0)
      ctx!.restore()

      // scrolling ground
      groundX = (groundX - SCROLL) % 24
      ctx!.fillStyle = '#ded894'
      ctx!.fillRect(0, height - groundH, width, groundH)
      ctx!.fillStyle = '#c8bf6e'
      for (let x = groundX; x < width; x += 24) ctx!.fillRect(x, height - groundH, 12, groundH)
      ctx!.fillStyle = '#77c043'
      ctx!.fillRect(0, height - groundH, width, 10)

      // score
      ctx!.fillStyle = 'rgba(255,255,255,0.85)'
      ctx!.font = 'bold 22px sans-serif'
      ctx!.textAlign = 'center'
      ctx!.fillText(String(score), width / 2, 54)

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousedown', flap)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousedown', flap)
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
