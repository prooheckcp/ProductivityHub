import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A snowstorm blowing across a frozen valley: two ranges of snow-capped
// mountains fade back into the haze, dark pines stand on the snowfield, and a
// stack of supply crates and a snowman sit half-buried in the drift at the
// bottom. The landscape is deterministic (seeded RNG) and baked once into an
// offscreen canvas, so every frame is a blit plus the flake and drift passes.

// --- Storm tuning ------------------------------------------------------------
const BASE_WIND = 5 // steady horizontal push (positive = blowing right)
const WIND_SWAY = 2.2 // slow oscillation on top of the base wind
const GUST_MAX = 10 // how hard a violent gust can spike
const GUST_EASE = 0.015 // how quickly the wind chases a new gust target
const FALL_MIN = 90 // px/s downward for the most distant flakes
const FALL_SPAN = 240 // extra px/s for the nearest flakes
const STREAK = 0.045 // seconds of motion drawn as a flake's motion-blur streak
// A soft icy blue-white rather than pure white — keeps the storm visible
// without washing out page content sitting in front of the overlay.
const SNOW_RGB = '206, 222, 244'

// --- Landscape palette -------------------------------------------------------
const FAR_ROCK = 'rgba(148, 172, 208, 0.28)'
const FAR_CAP = 'rgba(226, 238, 255, 0.42)'
const NEAR_ROCK = '#1a2946'
const NEAR_SHADE = '#131f36'
const NEAR_CAP = 'rgba(230, 240, 255, 0.88)'
const PINE_DARK = '#0d1a2e'
const CRATE_WOOD = '#8a5f38'
const CRATE_DARK = '#6b4527'
const CRATE_LINE = 'rgba(48, 28, 14, 0.55)'

type Flake = {
  x: number
  y: number
  depth: number // 0 (far, small, slow) → 1 (near, big, fast)
  wobblePhase: number
  wobbleSpeed: number
}

function rand(min: number, max: number): number {
  return min + Math.random() * (max - min)
}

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

function BlizzardDecoration(_props: DecorationProps): JSX.Element {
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

    let flakes: Flake[] = []
    // The static valley behind the storm.
    let scene: HTMLCanvasElement | null = null
    // Snow piled along the bottom — a bumpy profile that slowly grows as the
    // storm "deposits" snow, capped so it never climbs into page content.
    let drift: number[] = []
    let driftMax = 0

    // wind state — a base sway plus a gust that chases a randomized target so
    // the storm surges and eases unpredictably instead of blowing evenly.
    let gust = 0
    let gustTarget = 0
    let gustCountdown = 0

    function makeFlake(spawnAnywhere: boolean): Flake {
      const depth = Math.pow(Math.random(), 1.5) // bias toward distant flakes
      return {
        x: rand(-40, width),
        y: spawnAnywhere ? rand(0, height) : rand(-height * 0.3, -10),
        depth,
        wobblePhase: rand(0, Math.PI * 2),
        wobbleSpeed: rand(1.5, 4)
      }
    }

    // --- landscape -----------------------------------------------------------

    // One mountain: an asymmetric triangle with a shaded lee face and, when a
    // cap color is given, a snow cap whose lower edge is notched by a few
    // rock-colored teeth so it doesn't read as a flat stripe.
    function drawMountain(
      c: CanvasRenderingContext2D,
      rng: () => number,
      x: number,
      baseY: number,
      halfW: number,
      apexY: number,
      rock: string,
      shade: string,
      cap: string | null
    ): void {
      const lean = (rng() - 0.5) * halfW * 0.4
      const ax = x + lean
      const total = baseY - apexY

      c.fillStyle = rock
      c.beginPath()
      c.moveTo(x - halfW, baseY)
      c.lineTo(ax, apexY)
      c.lineTo(x + halfW, baseY)
      c.closePath()
      c.fill()

      // lee face — the downwind side sits in shadow
      c.fillStyle = shade
      c.beginPath()
      c.moveTo(ax, apexY)
      c.lineTo(x + halfW, baseY)
      c.lineTo(ax + halfW * 0.15, baseY)
      c.closePath()
      c.fill()

      if (!cap) return
      const capFrac = 0.2 + rng() * 0.16
      const capY = apexY + total * capFrac
      const lx = ax - (ax - (x - halfW)) * capFrac
      const rx = ax + (x + halfW - ax) * capFrac
      c.fillStyle = cap
      c.beginPath()
      c.moveTo(ax, apexY)
      c.lineTo(rx, capY)
      c.lineTo(lx, capY)
      c.closePath()
      c.fill()
      // notches biting up into the snowline
      c.fillStyle = rock
      const teeth = 3
      for (let i = 0; i < teeth; i++) {
        const t = (i + 0.5) / teeth
        const tx = lx + (rx - lx) * t
        const tw = (rx - lx) / (teeth * 2.6)
        c.beginPath()
        c.moveTo(tx - tw, capY + 1)
        c.lineTo(tx, capY - total * capFrac * (0.22 + rng() * 0.26))
        c.lineTo(tx + tw, capY + 1)
        c.closePath()
        c.fill()
      }
    }

    function drawPine(
      c: CanvasRenderingContext2D,
      rng: () => number,
      x: number,
      baseY: number,
      h: number
    ): void {
      const w = h * (0.4 + rng() * 0.14)
      c.fillStyle = '#3a2617'
      c.fillRect(x - h * 0.03, baseY - h * 0.18, h * 0.06, h * 0.18)
      const tiers = 4
      for (let i = 0; i < tiers; i++) {
        const t = i / tiers
        const apexY = baseY - h + h * 0.5 * t
        const bottomY = baseY - h * 0.14 - h * 0.62 * t
        const halfW = (w / 2) * (1 - t * 0.42)
        c.fillStyle = PINE_DARK
        c.beginPath()
        c.moveTo(x, apexY)
        c.lineTo(x + halfW, bottomY)
        c.lineTo(x - halfW, bottomY)
        c.closePath()
        c.fill()
        // snow settled on the windward edge of each tier
        c.fillStyle = `rgba(${SNOW_RGB}, 0.5)`
        c.beginPath()
        c.moveTo(x, apexY)
        c.lineTo(x - halfW, bottomY)
        c.lineTo(x - halfW * 0.35, bottomY)
        c.lineTo(x - halfW * 0.06, apexY + h * 0.06)
        c.closePath()
        c.fill()
      }
    }

    // A wooden supply crate with plank framing, an X brace and a snow cap.
    function drawCrate(c: CanvasRenderingContext2D, x: number, baseY: number, size: number, tilt: number): void {
      c.save()
      c.translate(x, baseY)
      c.rotate(tilt)
      c.fillStyle = CRATE_WOOD
      c.fillRect(-size / 2, -size, size, size)
      // darker lower planks for a bit of form
      c.fillStyle = CRATE_DARK
      c.fillRect(-size / 2, -size * 0.3, size, size * 0.3)
      c.strokeStyle = CRATE_LINE
      c.lineWidth = Math.max(1.5, size * 0.055)
      c.strokeRect(-size / 2, -size, size, size)
      // frame rails
      c.beginPath()
      c.moveTo(-size / 2, -size * 0.78)
      c.lineTo(size / 2, -size * 0.78)
      c.moveTo(-size / 2, -size * 0.22)
      c.lineTo(size / 2, -size * 0.22)
      c.stroke()
      // X brace
      c.beginPath()
      c.moveTo(-size / 2, -size * 0.78)
      c.lineTo(size / 2, -size * 0.22)
      c.moveTo(size / 2, -size * 0.78)
      c.lineTo(-size / 2, -size * 0.22)
      c.stroke()
      // snow piled on the lid, sagging over the windward edge
      c.fillStyle = `rgba(${SNOW_RGB}, 0.85)`
      c.beginPath()
      c.moveTo(-size / 2 - size * 0.06, -size)
      c.quadraticCurveTo(0, -size - size * 0.16, size / 2 + size * 0.04, -size)
      c.lineTo(size / 2 + size * 0.04, -size * 0.92)
      c.lineTo(-size / 2 - size * 0.06, -size * 0.88)
      c.closePath()
      c.fill()
      c.restore()
    }

    function drawSnowman(c: CanvasRenderingContext2D, x: number, baseY: number, s: number): void {
      const snow = `rgba(${SNOW_RGB}, 0.95)`
      const shade = `rgba(170, 192, 224, 0.9)`
      // three stacked balls, biggest at the bottom
      const balls: [number, number][] = [
        [baseY - s * 0.34, s * 0.36],
        [baseY - s * 0.86, s * 0.26],
        [baseY - s * 1.26, s * 0.19]
      ]
      // stick arms behind the body
      c.strokeStyle = '#4a3421'
      c.lineWidth = Math.max(1.6, s * 0.035)
      c.lineCap = 'round'
      c.beginPath()
      c.moveTo(x - s * 0.2, baseY - s * 0.92)
      c.lineTo(x - s * 0.58, baseY - s * 1.12)
      c.moveTo(x - s * 0.5, baseY - s * 1.06)
      c.lineTo(x - s * 0.6, baseY - s * 1.26)
      c.moveTo(x + s * 0.2, baseY - s * 0.9)
      c.lineTo(x + s * 0.56, baseY - s * 0.72)
      c.stroke()

      for (const [cy, r] of balls) {
        c.fillStyle = snow
        c.beginPath()
        c.arc(x, cy, r, 0, Math.PI * 2)
        c.fill()
        c.fillStyle = shade
        c.beginPath()
        c.arc(x + r * 0.34, cy + r * 0.1, r * 0.62, -Math.PI * 0.35, Math.PI * 0.5)
        c.fill()
      }
      // coal eyes + buttons
      c.fillStyle = '#1b1b22'
      c.beginPath()
      c.arc(x - s * 0.07, baseY - s * 1.3, s * 0.026, 0, Math.PI * 2)
      c.arc(x + s * 0.06, baseY - s * 1.3, s * 0.026, 0, Math.PI * 2)
      c.arc(x, baseY - s * 0.92, s * 0.028, 0, Math.PI * 2)
      c.arc(x, baseY - s * 0.8, s * 0.028, 0, Math.PI * 2)
      c.fill()
      // carrot nose
      c.fillStyle = '#e2802f'
      c.beginPath()
      c.moveTo(x, baseY - s * 1.26)
      c.lineTo(x + s * 0.17, baseY - s * 1.22)
      c.lineTo(x + s * 0.01, baseY - s * 1.19)
      c.closePath()
      c.fill()
      // scarf + hat
      c.fillStyle = '#b8354a'
      c.fillRect(x - s * 0.2, baseY - s * 1.11, s * 0.4, s * 0.07)
      c.fillRect(x + s * 0.06, baseY - s * 1.1, s * 0.09, s * 0.22)
      c.fillStyle = '#242430'
      c.fillRect(x - s * 0.26, baseY - s * 1.44, s * 0.52, s * 0.05)
      c.fillRect(x - s * 0.16, baseY - s * 1.66, s * 0.32, s * 0.24)
    }

    function buildScene(): HTMLCanvasElement {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      const off = document.createElement('canvas')
      off.width = Math.ceil(width * dpr)
      off.height = Math.ceil(height * dpr)
      const c = off.getContext('2d')!
      c.setTransform(dpr, 0, 0, dpr, 0, 0)

      const rng = makeRng(0x51e6a1)
      const horizon = height * 0.8

      // --- far range: pale and hazy, reading as distance ---
      // Drawn as ONE continuous ridge rather than a row of separate triangles:
      // at this alpha, overlapping triangles would double up and show as glassy
      // shards instead of a soft, distant skyline.
      const farBase = horizon - height * 0.02
      // Wide, low peaks: the far range has to stay mostly BELOW the near
      // range's summits so it shows through the valleys between them. Tall
      // narrow far peaks poke up between the near mountains and read as pale
      // spikes rather than distance.
      const farStep = width * 0.13
      const peaks: [number, number][] = []
      c.beginPath()
      c.moveTo(-width * 0.14, farBase)
      for (let x = -width * 0.14; x < width * 1.16; x += farStep) {
        const apexY = farBase - height * (0.08 + rng() * 0.1)
        peaks.push([x, apexY])
        c.lineTo(x, apexY)
        // valley between this peak and the next
        c.lineTo(x + farStep * 0.5, farBase - height * (0.015 + rng() * 0.03))
      }
      c.lineTo(width * 1.16, farBase)
      c.closePath()
      c.fillStyle = FAR_ROCK
      c.fill()
      // pale caps on the taller far peaks only
      c.fillStyle = FAR_CAP
      for (const [px, py] of peaks) {
        if (farBase - py < height * 0.12) continue
        const capH = (farBase - py) * 0.22
        c.beginPath()
        c.moveTo(px, py)
        c.lineTo(px + capH * 0.7, py + capH)
        c.lineTo(px - capH * 0.7, py + capH)
        c.closePath()
        c.fill()
      }

      // --- near range: dark rock with bright caps ---
      const nearBase = horizon + height * 0.05
      for (let x = -width * 0.14; x < width * 1.14; x += width * 0.24) {
        const halfW = width * (0.15 + rng() * 0.1)
        const apexY = nearBase - height * (0.22 + rng() * 0.2)
        drawMountain(c, rng, x, nearBase, halfW, apexY, NEAR_ROCK, NEAR_SHADE, NEAR_CAP)
      }

      // --- the snowfield the foreground props stand on ---
      const fieldTop = horizon + height * 0.035
      const field = c.createLinearGradient(0, fieldTop, 0, height)
      field.addColorStop(0, `rgba(${SNOW_RGB}, 0.2)`)
      field.addColorStop(0.5, `rgba(${SNOW_RGB}, 0.4)`)
      field.addColorStop(1, `rgba(${SNOW_RGB}, 0.52)`)
      c.fillStyle = field
      c.beginPath()
      c.moveTo(0, height)
      c.lineTo(0, fieldTop + 10)
      // a gently undulating snowline rather than a ruled edge
      for (let x = 0; x <= width; x += Math.max(40, width / 18)) {
        c.lineTo(x, fieldTop + Math.sin(x * 0.012) * 8 + Math.cos(x * 0.031) * 5)
      }
      c.lineTo(width, height)
      c.closePath()
      c.fill()

      // --- pines standing on the field ---
      const pineBase = height * 0.9
      const pineCount = Math.max(4, Math.round(width / 210))
      for (let i = 0; i < pineCount; i++) {
        const px = (width / pineCount) * (i + 0.5) + (rng() - 0.5) * (width / pineCount) * 0.8
        const ph = height * (0.1 + rng() * 0.1)
        drawPine(c, rng, px, pineBase + rng() * height * 0.02, ph)
      }

      // --- wind-sculpted snow hummocks in front of the pines ---
      c.fillStyle = `rgba(${SNOW_RGB}, 0.34)`
      for (let i = 0; i < 7; i++) {
        const mx = rng() * width
        const mw = width * (0.06 + rng() * 0.1)
        const mh = height * (0.014 + rng() * 0.022)
        const my = height * (0.9 + rng() * 0.05)
        c.beginPath()
        c.ellipse(mx, my, mw, mh, 0, Math.PI, Math.PI * 2)
        c.closePath()
        c.fill()
      }

      // --- foreground props: a crate stack, a lone crate, a snowman ---
      const propBase = height * 0.955
      const crate = Math.max(30, Math.min(58, width * 0.042))
      const stackX = width * 0.17
      drawCrate(c, stackX, propBase, crate, 0)
      drawCrate(c, stackX + crate * 0.92, propBase, crate * 0.82, 0.04)
      drawCrate(c, stackX + crate * 0.34, propBase - crate, crate * 0.7, -0.07)

      drawCrate(c, width * 0.78, propBase + crate * 0.1, crate * 0.9, 0.06)
      drawCrate(c, width * 0.86, propBase + crate * 0.14, crate * 0.62, -0.12)

      drawSnowman(c, width * 0.53, propBase - crate * 0.05, crate * 1.5)

      return off
    }

    function build(): void {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      width = window.innerWidth
      height = window.innerHeight
      canvas!.width = Math.ceil(width * dpr)
      canvas!.height = Math.ceil(height * dpr)
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)

      const count = Math.max(140, Math.min(420, Math.round((width * height) / 3200)))
      flakes = Array.from({ length: count }, () => makeFlake(true))

      scene = buildScene()

      // seed the drift with gentle random bumps; grows toward driftMax over time
      const cols = Math.max(12, Math.round(width / 60))
      driftMax = Math.min(70, height * 0.09)
      drift = Array.from({ length: cols + 1 }, () => rand(6, 16))
    }

    function onResize(): void {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      width = window.innerWidth
      height = window.innerHeight
      canvas!.width = Math.ceil(width * dpr)
      canvas!.height = Math.ceil(height * dpr)
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
      // Rebuilding the valley on every resize event stalls a window drag; let
      // the cached scene stretch until the window settles.
      window.clearTimeout(resizeTimer)
      resizeTimer = window.setTimeout(build, 140)
    }

    function drawDrift(elapsed: number, dt: number): void {
      if (!drift.length) return
      const step = width / (drift.length - 1)
      ctx!.beginPath()
      ctx!.moveTo(0, height)
      for (let i = 0; i < drift.length; i++) {
        // slowly accumulate toward the cap, with a lazy sway on the surface
        if (drift[i] < driftMax) drift[i] += dt * rand(0.5, 1.6)
        const sway = Math.sin(elapsed * 0.6 + i * 0.7) * 3
        const x = i * step
        const y = height - drift[i] - sway
        if (i === 0) ctx!.lineTo(x, y)
        else {
          // smooth the crest between bumps
          const px = (i - 1) * step
          ctx!.quadraticCurveTo((px + x) / 2, y, x, y)
        }
      }
      ctx!.lineTo(width, height)
      ctx!.closePath()
      const grad = ctx!.createLinearGradient(0, height - driftMax, 0, height)
      grad.addColorStop(0, `rgba(${SNOW_RGB}, 0.52)`)
      grad.addColorStop(1, `rgba(${SNOW_RGB}, 0.72)`)
      ctx!.fillStyle = grad
      ctx!.fill()
    }

    function tick(now: number): void {
      const elapsed = (now - startTime) / 1000
      const dt = Math.min(0.05, (now - lastTime) / 1000)
      lastTime = now

      // pick a fresh gust target every so often, then ease toward it
      gustCountdown -= dt
      if (gustCountdown <= 0) {
        gustTarget = rand(-2, GUST_MAX)
        gustCountdown = rand(0.4, 2.2)
      }
      gust += (gustTarget - gust) * GUST_EASE
      const wind = BASE_WIND + Math.sin(elapsed * 0.6) * WIND_SWAY + gust
      const gustNorm = Math.max(0, Math.min(1, gust / GUST_MAX))

      ctx!.clearRect(0, 0, width, height)

      // The valley sits behind the storm, dimmed slightly so page content in
      // front of the overlay stays readable.
      if (scene) {
        ctx!.globalAlpha = 0.82
        ctx!.drawImage(scene, 0, 0, width, height)
        ctx!.globalAlpha = 1
      }

      // faint haze that thickens only slightly during the strongest gusts —
      // kept low so it reads as blowing snow, not a screen-dimming fog
      ctx!.fillStyle = `rgba(${SNOW_RGB}, ${0.008 + gustNorm * 0.03})`
      ctx!.fillRect(0, 0, width, height)

      ctx!.lineCap = 'round'
      for (const p of flakes) {
        const fall = FALL_MIN + p.depth * FALL_SPAN
        p.wobblePhase += dt * p.wobbleSpeed
        const wobble = Math.sin(p.wobblePhase) * 26 * p.depth
        const push = wind * (35 + p.depth * 95)

        const vx = push + wobble
        p.x += vx * dt
        p.y += fall * dt

        // wrap around: exit right/bottom, re-enter left/top
        if (p.y > height + 12) {
          p.y = rand(-40, -10)
          p.x = rand(-40, width)
        }
        if (p.x > width + 20) p.x = -20
        else if (p.x < -40) p.x = width + 10

        const alpha = 0.18 + p.depth * 0.34
        ctx!.strokeStyle = `rgba(${SNOW_RGB}, ${alpha})`
        ctx!.lineWidth = 0.6 + p.depth * 2
        ctx!.beginPath()
        ctx!.moveTo(p.x, p.y)
        ctx!.lineTo(p.x - vx * STREAK, p.y - fall * STREAK)
        ctx!.stroke()
      }

      drawDrift(elapsed, dt)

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

export const blizzard: Gradient = {
  id: 'blizzard',
  name: 'Blizzard 🌨️',
  stops: ['#0a1730', '#33517f'],
  contrast: '#ffffff',
  kind: 'effect',
  decoration: 'blizzard',
  unlockedBy: null,
  cardTint: '#e8eef8',
  Decoration: BlizzardDecoration
}
