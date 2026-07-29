import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// --- Scene tuning ------------------------------------------------------------
// A single large cherry blossom tree drawn procedurally: a recursive, tapering
// branch structure topped with fluffy blossom clusters, over a soft dawn glow,
// with petals drifting off the canopy on a gentle wind.
//
// Cost matters here — this runs the moment the theme is applied, so the tree is
// deliberately cheap to grow: a shallow recursion with a hard cap on blossom
// clusters, baked once into three cached layers (glow / branches / canopy).
// Every frame is then just three blits plus the petal pass, and the tree sways
// because the two tree layers are blitted through a shear transform anchored at
// the ground — the canopy leans a little further than the trunk, so it rustles
// against the branches instead of moving like a rigid cutout.

const TRUNK_COLORS = ['#7a5443', '#6b4436', '#5c3a2e']
// Layered from pale to deep so the canopy reads as soft, sunlit blossom masses
// rather than flat pink blobs.
const BLOSSOM_COLORS = ['#ffe3ef', '#ffc8de', '#f9a8ca', '#f386b0']
const PETAL_COLORS = ['#ffd0e2', '#ffbcd6', '#f9a8ca']

// Hard ceiling on canopy detail. The old tree grew to depth 9 with a ~2.9
// branching factor (≈17k limbs, >100k blossom arcs) which is what made the
// theme take seconds to appear. A few hundred clusters is visually equivalent
// at this scale and builds in a couple of milliseconds.
const MAX_BLOSSOMS = 300
// Horizontal breathing room baked into the cached layers so the sway shear
// never drags an empty edge into view.
const PAD = 72
// How far the trunk / canopy lean per pixel of height, at full gust.
const TRUNK_SWAY = 0.011
const CANOPY_SWAY = 0.024

function rand(rng: () => number, min: number, max: number): number {
  return min + rng() * (max - min)
}

// Small deterministic PRNG (mulberry32) so the tree's shape is identical on
// every build — resizing shouldn't grow a whole new tree.
function makeRng(seed: number): () => number {
  let s = seed >>> 0
  return () => {
    s = (s + 0x6d2b79f5) >>> 0
    let t = s
    t = Math.imul(t ^ (t >>> 15), t | 1)
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61)
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296
  }
}

type BlossomPoint = { x: number; y: number; r: number }

type Petal = {
  x: number
  y: number
  size: number
  rot: number
  spin: number
  fall: number
  sway: number
  swayPhase: number
  color: string
}

type Layer = { cvs: HTMLCanvasElement; c: CanvasRenderingContext2D }

function SakuraDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let startTime = performance.now()
    let lastTime = startTime
    let resizeTimer = 0

    // Static layers, pre-rendered once per build. Kept separate so the tree can
    // sway without re-rendering it and without dragging the glow along with it.
    let glowLayer: Layer | null = null
    let branchLayer: Layer | null = null
    let canopyLayer: Layer | null = null
    // Where petals are born (roughly the canopy footprint).
    let canopy = { x: 0, y: 0, w: 0, h: 0 }
    let petals: Petal[] = []

    function dprOf(): number {
      return Math.min(window.devicePixelRatio || 1, 2)
    }

    // A padded offscreen layer whose logical origin is inset by PAD, so drawing
    // can spill past both screen edges and still survive the sway shear.
    function makeLayer(): Layer {
      const dpr = dprOf()
      const cvs = document.createElement('canvas')
      cvs.width = Math.ceil((width + PAD * 2) * dpr)
      cvs.height = Math.ceil(height * dpr)
      const c = cvs.getContext('2d')!
      c.setTransform(dpr, 0, 0, dpr, PAD * dpr, 0)
      return { cvs, c }
    }

    function drawPetalShape(c: CanvasRenderingContext2D, s: number): void {
      // A single rounded blossom petal with a soft notch at the wide end.
      c.beginPath()
      c.moveTo(0, -s)
      c.bezierCurveTo(s * 0.9, -s * 0.6, s * 0.7, s * 0.6, 0, s)
      c.bezierCurveTo(-s * 0.7, s * 0.6, -s * 0.9, -s * 0.6, 0, -s)
      c.closePath()
      c.fill()
    }

    function drawBlossomCluster(
      c: CanvasRenderingContext2D,
      rng: () => number,
      cx: number,
      cy: number,
      spread: number
    ): void {
      const puffs = 3 + Math.floor(rng() * 3)
      for (let i = 0; i < puffs; i++) {
        const px = cx + rand(rng, -spread, spread)
        const py = cy + rand(rng, -spread, spread)
        const r = rand(rng, spread * 0.6, spread * 1.15)
        c.globalAlpha = rand(rng, 0.45, 0.8)
        c.fillStyle = BLOSSOM_COLORS[Math.floor(rng() * BLOSSOM_COLORS.length)]
        c.beginPath()
        c.arc(px, py, r, 0, Math.PI * 2)
        c.fill()
      }
      // One crisp little five-petal flower on a minority of clusters — enough
      // detail to read as blossom up close, cheap enough to stay fast.
      if (rng() < 0.28) {
        const fx = cx + rand(rng, -spread * 0.6, spread * 0.6)
        const fy = cy + rand(rng, -spread * 0.6, spread * 0.6)
        const fs = rand(rng, spread * 0.26, spread * 0.38)
        c.save()
        c.translate(fx, fy)
        c.rotate(rng() * Math.PI)
        c.globalAlpha = 0.9
        c.fillStyle = '#fff2f8'
        for (let p = 0; p < 5; p++) {
          c.save()
          c.rotate((p / 5) * Math.PI * 2)
          drawPetalShape(c, fs)
          c.restore()
        }
        c.fillStyle = '#f9c0d8'
        c.beginPath()
        c.arc(0, 0, fs * 0.32, 0, Math.PI * 2)
        c.fill()
        c.restore()
      }
      c.globalAlpha = 1
    }

    function growBranch(
      c: CanvasRenderingContext2D,
      rng: () => number,
      x: number,
      y: number,
      len: number,
      angle: number,
      lineWidth: number,
      depth: number,
      blossoms: BlossomPoint[]
    ): void {
      // Slight curve on each limb reads far more organic than straight sticks.
      const curve = rand(rng, -0.28, 0.28)
      const midAngle = angle + curve * 0.5
      const ex = x + Math.cos(angle + curve) * len
      const ey = y + Math.sin(angle + curve) * len
      const cx = x + Math.cos(midAngle) * len * 0.5
      const cy = y + Math.sin(midAngle) * len * 0.5

      c.lineWidth = lineWidth
      c.lineCap = 'round'
      c.strokeStyle = TRUNK_COLORS[Math.min(TRUNK_COLORS.length - 1, 3 - Math.min(3, depth))] ?? TRUNK_COLORS[0]
      c.beginPath()
      c.moveTo(x, y)
      c.quadraticCurveTo(cx, cy, ex, ey)
      c.stroke()

      if (depth <= 0 || len < 18) {
        if (blossoms.length < MAX_BLOSSOMS) blossoms.push({ x: ex, y: ey, r: rand(rng, 16, 30) })
        return
      }

      // Blossoms also cling along the upper, thinner limbs — not just the tips.
      if (depth <= 2 && rng() < 0.5 && blossoms.length < MAX_BLOSSOMS) {
        blossoms.push({ x: ex, y: ey, r: rand(rng, 13, 22) })
      }

      const children = rng() < 0.2 && depth >= 3 ? 3 : 2
      for (let i = 0; i < children; i++) {
        const spread = rand(rng, 0.3, 0.66) * (i % 2 === 0 ? 1 : -1)
        const nextLen = len * rand(rng, 0.68, 0.82)
        growBranch(c, rng, ex, ey, nextLen, angle + curve + spread, lineWidth * 0.72, depth - 1, blossoms)
      }
      // Occasional straight-ish continuation keeps the canopy from splitting
      // too symmetrically — restricted to the lower limbs so it doesn't
      // multiply the leaf count.
      if (depth >= 4 && rng() < 0.45) {
        growBranch(c, rng, ex, ey, len * 0.72, angle + curve + rand(rng, -0.15, 0.15), lineWidth * 0.7, depth - 1, blossoms)
      }
    }

    function buildLayers(): void {
      // --- soft dawn glow behind everything ---
      glowLayer = makeLayer()
      const g = glowLayer.c
      const glow = g.createRadialGradient(
        width * 0.72,
        height * 0.18,
        0,
        width * 0.72,
        height * 0.18,
        Math.max(width, height) * 0.9
      )
      glow.addColorStop(0, 'rgba(255, 244, 249, 0.55)')
      glow.addColorStop(0.5, 'rgba(255, 224, 238, 0.18)')
      glow.addColorStop(1, 'rgba(255, 224, 238, 0)')
      g.fillStyle = glow
      g.fillRect(-PAD, 0, width + PAD * 2, height)

      // A soft ground shadow anchors the trunk (stays put; it isn't swayed).
      const baseX = width * 0.24
      const trunkLen = Math.max(140, height * 0.22)
      g.save()
      g.globalAlpha = 0.12
      g.fillStyle = '#b25a86'
      g.beginPath()
      g.ellipse(baseX, height - 4, trunkLen * 0.7, 18, 0, 0, Math.PI * 2)
      g.fill()
      g.restore()

      // --- the tree: branches on one layer, blossoms on another ---
      branchLayer = makeLayer()
      const blossoms: BlossomPoint[] = []
      const rng = makeRng(0x5a4b12)
      const depth = width < 720 ? 5 : 6
      // Lean the trunk gently up-and-right so the canopy sprawls across the
      // top of the screen.
      growBranch(
        branchLayer.c,
        rng,
        baseX,
        height + 8,
        trunkLen,
        -Math.PI / 2 + 0.18,
        Math.max(18, trunkLen * 0.15),
        depth,
        blossoms
      )

      canopyLayer = makeLayer()
      const clusterRng = makeRng(0x1f77b4)
      for (const b of blossoms) {
        drawBlossomCluster(canopyLayer.c, clusterRng, b.x, b.y, b.r)
      }

      canopy = {
        x: blossoms.reduce((m, b) => Math.min(m, b.x), width),
        y: blossoms.reduce((m, b) => Math.min(m, b.y), height),
        w: 0,
        h: 0
      }
      const maxX = blossoms.reduce((m, b) => Math.max(m, b.x), 0)
      const maxY = blossoms.reduce((m, b) => Math.max(m, b.y), 0)
      canopy.w = Math.max(1, maxX - canopy.x)
      canopy.h = Math.max(1, maxY - canopy.y)
    }

    function spawnPetal(fresh: boolean): Petal {
      // Petals are born within the canopy footprint and drift down & across.
      const r = Math.random
      return {
        x: canopy.x + r() * canopy.w,
        y: fresh ? -20 : canopy.y + r() * canopy.h,
        size: 4 + r() * 4,
        rot: r() * Math.PI * 2,
        spin: (r() - 0.5) * 0.06,
        fall: 22 + r() * 24,
        sway: 18 + r() * 26,
        swayPhase: r() * Math.PI * 2,
        color: PETAL_COLORS[Math.floor(r() * PETAL_COLORS.length)]
      }
    }

    // Cheap part of a resize: match the visible canvas to the window so the
    // frame isn't letterboxed. The expensive tree rebuild is debounced.
    function resizeCanvas(): void {
      width = window.innerWidth
      height = window.innerHeight
      const dpr = dprOf()
      canvas!.width = Math.ceil(width * dpr)
      canvas!.height = Math.ceil(height * dpr)
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
    }

    function build(): void {
      resizeCanvas()
      buildLayers()
      const petalCount = Math.max(20, Math.min(46, Math.round(width / 34)))
      petals = Array.from({ length: petalCount }, () => spawnPetal(false))
    }

    function onResize(): void {
      // Rescale immediately (the cached layers just stretch for a moment),
      // regrow the tree once the window settles.
      resizeCanvas()
      window.clearTimeout(resizeTimer)
      resizeTimer = window.setTimeout(build, 140)
    }

    function drawPetal(p: Petal): void {
      ctx!.save()
      ctx!.translate(p.x, p.y)
      ctx!.rotate(p.rot)
      ctx!.globalAlpha = 0.85
      ctx!.fillStyle = p.color
      drawPetalShape(ctx!, p.size)
      ctx!.restore()
    }

    // Blit a padded layer through a shear anchored at the ground line, so the
    // base stays planted and everything above it leans by `lean` px/px.
    function blitSwayed(layer: Layer, lean: number, bob: number, alpha: number): void {
      const dpr = dprOf()
      ctx!.save()
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
      ctx!.transform(1, 0, -lean, 1, lean * height, bob)
      ctx!.globalAlpha = alpha
      ctx!.drawImage(layer.cvs, -PAD, 0, width + PAD * 2, height)
      ctx!.restore()
    }

    function tick(now: number): void {
      const elapsed = (now - startTime) / 1000
      const dt = Math.min(0.05, (now - lastTime) / 1000)
      lastTime = now

      const dpr = dprOf()
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
      ctx!.clearRect(0, 0, width, height)

      // Two detuned sines read as a breeze that swells and eases rather than a
      // metronome; the slow envelope adds occasional stronger gusts.
      const envelope = 0.55 + 0.45 * Math.sin(elapsed * 0.17)
      const swayBase = (Math.sin(elapsed * 0.5) * 0.65 + Math.sin(elapsed * 0.21 + 1.3) * 0.35) * envelope

      // The whole tree sits behind UI content as an atmospheric backdrop rather
      // than a solid pink wall — page text stays readable.
      if (glowLayer) {
        ctx!.drawImage(glowLayer.cvs, -PAD, 0, width + PAD * 2, height)
      }
      if (branchLayer) blitSwayed(branchLayer, swayBase * TRUNK_SWAY, 0, 0.68)
      if (canopyLayer) {
        // The canopy leans further and bobs slightly, so blossom masses drift
        // against the limbs holding them.
        blitSwayed(canopyLayer, swayBase * CANOPY_SWAY, Math.sin(elapsed * 0.75) * 2.5, 0.68)
      }
      ctx!.globalAlpha = 1

      const wind = Math.sin(elapsed * 0.3) * 0.6 + 0.5 // 0..1-ish gentle gusts
      for (const p of petals) {
        p.swayPhase += dt * 1.4
        p.y += p.fall * dt
        p.x += Math.sin(p.swayPhase) * p.sway * dt + wind * 14 * dt
        p.rot += p.spin + wind * 0.01
        if (p.y > height + 20 || p.x > width + 30) {
          Object.assign(p, spawnPetal(true))
        }
        drawPetal(p)
      }
      ctx!.globalAlpha = 1

      frame = requestAnimationFrame(tick)
    }

    build()
    startTime = performance.now()
    lastTime = startTime
    window.addEventListener('resize', onResize)
    frame = requestAnimationFrame(tick)

    return () => {
      cancelAnimationFrame(frame)
      window.clearTimeout(resizeTimer)
      window.removeEventListener('resize', onResize)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const sakura: Gradient = {
  id: 'sakura',
  name: 'Sakura 🌸',
  // A soft dawn sky — pale cream at the top easing into warm blossom pink —
  // so the hand-drawn cherry tree reads against a real sky rather than a flat
  // wash.
  stops: ['#fff4f8', '#f7b8d2'],
  // A deep rose, picked to pop against the pale pink background.
  contrast: '#c81d63',
  kind: 'effect',
  decoration: 'sakura',
  unlockedBy: 'timers-1',
  cardTint: '#fcd3e4',
  Decoration: SakuraDecoration
}
