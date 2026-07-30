import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// A deep, crowded evergreen forest drawn procedurally: three depth layers of
// layered fir trees fading back into atmospheric haze, over a dark forest
// floor, with leaves tumbling down on a gentle wind. The treeline is
// deterministic (seeded RNG) so it stays put across resizes and is cached to
// an offscreen canvas — each frame is just a blit plus the moving passes.
//
// Living in the scene: birds cross the sky behind the treetops, fireflies drift
// through the understory, and a few ground animals (rabbits, foxes, a deer)
// wander along the forest floor in front of the near treeline, pausing to graze
// and occasionally turning back the way they came.

const TRUNK_COLOR = '#6b4326'
const TRUNK_SHADOW = '#4a2c17'
const TRUNK_HIGHLIGHT = '#835636'
const LEAF_COLORS = ['#5fae5f', '#3f9d54', '#2f8f47', '#e0a53a', '#d9773a', '#c94f2e']

// Each layer is drawn back-to-front. Further layers are smaller, lighter and
// bluer (aerial perspective); the near layer is big, dark and rich.
type Layer = {
  seed: number
  baseline: number // fraction of height where the trees are rooted
  minH: number // tree height as a fraction of viewport height
  maxH: number
  spacing: number // px between trunks (smaller = more crowded)
  colors: [string, string] // [tier fill, shadow side]
  round: number // chance a tree is a rounded broadleaf instead of a fir
  /**
   * Trunk length as a fraction of tree height, which also sets where the canopy
   * starts. The near row runs long: its foliage is painted over the animals, so
   * a short trunk would drop the leaf line onto the forest floor and swallow
   * them. A tall trunk leaves a clear band to walk in.
   */
  trunkFrac: number
}

const LAYERS: Layer[] = [
  { seed: 0x1a2b, baseline: 0.64, minH: 0.2, maxH: 0.3, spacing: 54, colors: ['#8fc4a6', '#78b394'], round: 0.15, trunkFrac: 0.26 },
  { seed: 0x3c4d, baseline: 0.8, minH: 0.3, maxH: 0.42, spacing: 74, colors: ['#3f9160', '#2f7a4c'], round: 0.22, trunkFrac: 0.26 },
  { seed: 0x5e6f, baseline: 0.97, minH: 0.4, maxH: 0.54, spacing: 100, colors: ['#1d5f36', '#12492a'], round: 0.18, trunkFrac: 0.44 }
]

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

type Leaf = {
  x: number
  y: number
  size: number
  rot: number
  spin: number
  fall: number
  sway: number
  swayPhase: number
  flip: number
  color: string
}

type Species = 'rabbit' | 'fox' | 'deer'

// A ground animal walking the forest floor. `y` is its feet line, `dir` which
// way it faces, `gait` the leg/hop cycle, and `rest` how long it stays parked
// before setting off again.
type Critter = {
  species: Species
  x: number
  y: number
  scale: number
  dir: 1 | -1
  speed: number
  gait: number
  rest: number
  nextRest: number
}

type Bird = { x: number; y: number; scale: number; dir: 1 | -1; speed: number; flap: number; flapRate: number }

type Firefly = { x: number; y: number; phase: number; rate: number; drift: number; radius: number }

function rnd(min: number, max: number): number {
  return min + Math.random() * (max - min)
}

function ForestDecoration(_props: DecorationProps): JSX.Element {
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

    // The treeline is baked in two pieces so the animals can be sandwiched
    // between them: the far layers and the forest-floor shadow behind, the whole
    // near row (logs *and* their foliage) in front. Each tree draws its trunk
    // before its own canopy, so a log always sits behind the leaves growing out
    // of it, and animals — painted between the two canvases — pass behind both.
    let sceneBack: HTMLCanvasElement | null = null
    let sceneFront: HTMLCanvasElement | null = null
    let leaves: Leaf[] = []
    let critters: Critter[] = []
    let birds: Bird[] = []
    let fireflies: Firefly[] = []

    const firTrunkH = (h: number, frac: number): number => Math.max(10, h * frac)
    const broadTrunkH = (h: number, frac: number): number => Math.max(12, h * Math.max(0.4, frac))

    // A tall, chunky log so the trunk reads clearly below the canopy rather
    // than hiding under it.
    function drawTrunk(
      c: CanvasRenderingContext2D,
      x: number,
      baseY: number,
      w: number,
      trunkH: number
    ): void {
      const trunkW = Math.max(5, w * 0.16)
      const tx = x - trunkW / 2
      const ty = baseY - trunkH
      c.fillStyle = TRUNK_COLOR
      c.fillRect(tx, ty, trunkW, trunkH)
      c.fillStyle = TRUNK_HIGHLIGHT
      c.fillRect(tx, ty, trunkW * 0.34, trunkH)
      c.fillStyle = TRUNK_SHADOW
      c.fillRect(tx + trunkW * 0.72, ty, trunkW * 0.28, trunkH)
    }

    function drawFirCanopy(
      c: CanvasRenderingContext2D,
      x: number,
      baseY: number,
      w: number,
      h: number,
      fill: string,
      shadow: string,
      trunkFrac: number
    ): void {
      const trunkH = firTrunkH(h, trunkFrac)
      const canopyTop = baseY - h
      // Start the canopy just above the top of the trunk so the log stays
      // visible beneath it.
      const canopyBottom = baseY - trunkH * 0.82
      const canopyH = canopyBottom - canopyTop
      // Three overlapping triangular tiers, widest at the bottom, give the
      // classic layered fir silhouette instead of one flat triangle.
      const tiers = 3
      for (let i = 0; i < tiers; i++) {
        const apexY = canopyTop + canopyH * (i / tiers) * 0.5
        const tierBottomY = canopyBottom - canopyH * (i / tiers) * 0.78
        const halfW = (w / 2) * (1 - i * 0.2)
        // shadow half (right side a touch darker for form)
        c.fillStyle = shadow
        c.beginPath()
        c.moveTo(x, apexY)
        c.lineTo(x + halfW, tierBottomY)
        c.lineTo(x, tierBottomY)
        c.closePath()
        c.fill()
        // lit half
        c.fillStyle = fill
        c.beginPath()
        c.moveTo(x, apexY)
        c.lineTo(x - halfW, tierBottomY)
        c.lineTo(x, tierBottomY)
        c.closePath()
        c.fill()
      }
    }

    function drawBroadleafCrown(
      c: CanvasRenderingContext2D,
      rng: () => number,
      x: number,
      baseY: number,
      w: number,
      h: number,
      fill: string,
      shadow: string,
      trunkFrac: number
    ): void {
      const trunkH = broadTrunkH(h, trunkFrac)
      // A blobby round crown built from overlapping circles.
      const crownY = baseY - trunkH - (h - trunkH) * 0.42
      const r = (h - trunkH) * 0.5
      const puffs = 6
      for (let i = 0; i < puffs; i++) {
        const px = x + (rng() - 0.5) * w * 0.7
        const py = crownY + (rng() - 0.5) * r * 0.9
        const pr = r * (0.5 + rng() * 0.5)
        c.fillStyle = i % 2 === 0 ? fill : shadow
        c.beginPath()
        c.arc(px, py, pr, 0, Math.PI * 2)
        c.fill()
      }
    }

    function newLayerCanvas(): { cvs: HTMLCanvasElement; c: CanvasRenderingContext2D } {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      const cvs = document.createElement('canvas')
      cvs.width = width * dpr
      cvs.height = height * dpr
      const c = cvs.getContext('2d')!
      c.setTransform(dpr, 0, 0, dpr, 0, 0)
      return { cvs, c }
    }

    // Returns [back, front]. The last LAYERS entry — the big near trees whose
    // trunks stand on the forest floor — goes on the front canvas; everything
    // behind it, including the dark understory wash, goes on the back canvas.
    function buildScene(): [HTMLCanvasElement, HTMLCanvasElement] {
      const back = newLayerCanvas()
      const front = newLayerCanvas()

      LAYERS.forEach((layer, li) => {
        const isFront = li === LAYERS.length - 1
        // The near row goes entirely on the front canvas — trunk first, then its
        // own canopy — so the foliage covers both the log it grows from and any
        // animal walking past behind it.
        const c = isFront ? front.c : back.c
        const trunkC = c
        const rng = makeRng(layer.seed)
        const baseY = height * layer.baseline
        if (li < LAYERS.length - 1) {
          // A soft haze band behind each further-back layer reads as depth/mist.
          const haze = c.createLinearGradient(0, baseY - height * layer.maxH, 0, baseY)
          haze.addColorStop(0, 'rgba(255,255,255,0)')
          haze.addColorStop(1, `rgba(235,245,240,${0.14 - li * 0.04})`)
          c.fillStyle = haze
          c.fillRect(0, baseY - height * layer.maxH, width, height * layer.maxH)
        } else {
          // A dark, opaque understory painted *behind* the front row so the
          // trunks stand against forest shadow — never sky showing through the
          // gaps between trees. This goes on the BACK canvas even though we're
          // in the front layer's pass: the animals walk on top of this shadow
          // and behind the trunks drawn below.
          const bc = back.c
          const under = bc.createLinearGradient(0, height * 0.73, 0, height * 0.92)
          under.addColorStop(0, 'rgba(13, 48, 26, 0)')
          under.addColorStop(0.6, 'rgba(11, 42, 23, 0.85)')
          under.addColorStop(1, '#0a3a1e')
          bc.fillStyle = under
          bc.fillRect(0, height * 0.73, width, height - height * 0.73)
        }

        // Overshoot both edges so the treeline never shows a gap at the sides,
        // and jitter each trunk off the grid so it doesn't look planted in rows.
        for (let x = -layer.spacing; x < width + layer.spacing; x += layer.spacing) {
          const jx = x + (rng() - 0.5) * layer.spacing * 0.9
          const h = height * (layer.minH + rng() * (layer.maxH - layer.minH))
          const w = h * (0.62 + rng() * 0.22)
          const by = baseY + (rng() - 0.5) * height * 0.02
          if (rng() < layer.round) {
            const bw = w * 1.1
            drawTrunk(trunkC, jx, by, bw, broadTrunkH(h, layer.trunkFrac))
            drawBroadleafCrown(c, rng, jx, by, bw, h, layer.colors[0], layer.colors[1], layer.trunkFrac)
          } else {
            drawTrunk(trunkC, jx, by, w, firTrunkH(h, layer.trunkFrac))
            drawFirCanopy(c, jx, by, w, h, layer.colors[0], layer.colors[1], layer.trunkFrac)
          }
        }
      })

      return [back.cvs, front.cvs]
    }

    function spawnLeaf(fresh: boolean): Leaf {
      const r = Math.random
      return {
        x: r() * width,
        y: fresh ? -30 : r() * height,
        size: 6 + r() * 8,
        rot: r() * Math.PI * 2,
        spin: (r() - 0.5) * 0.08,
        fall: 26 + r() * 34,
        sway: 24 + r() * 40,
        swayPhase: r() * Math.PI * 2,
        flip: 0.6 + r() * 0.4,
        color: LEAF_COLORS[Math.floor(r() * LEAF_COLORS.length)]
      }
    }

    // --- animals -------------------------------------------------------------

    const SPECIES_SCALE: Record<Species, [number, number]> = {
      rabbit: [22, 30],
      fox: [30, 40],
      deer: [58, 76]
    }
    const SPECIES_SPEED: Record<Species, [number, number]> = {
      rabbit: [46, 74],
      fox: [58, 88],
      deer: [26, 42]
    }

    function spawnCritter(species: Species, offscreen: boolean): Critter {
      const dir: 1 | -1 = Math.random() < 0.5 ? 1 : -1
      const [sMin, sMax] = SPECIES_SCALE[species]
      const [vMin, vMax] = SPECIES_SPEED[species]
      // Deeper animals walk higher up the floor and are drawn smaller, so the
      // group reads as spread through the understory rather than on one line.
      const depth = Math.random()
      return {
        species,
        x: offscreen ? (dir === 1 ? -80 : width + 80) : rnd(0, width),
        // Kept just clear of the bottom edge so no animal is half cut off.
        y: height * (0.865 + depth * 0.095),
        scale: rnd(sMin, sMax) * (0.78 + depth * 0.3),
        dir,
        speed: rnd(vMin, vMax) * (0.8 + depth * 0.3),
        gait: Math.random() * Math.PI * 2,
        rest: 0,
        nextRest: rnd(2.5, 7)
      }
    }

    function spawnBird(offscreen: boolean): Bird {
      const dir: 1 | -1 = Math.random() < 0.5 ? 1 : -1
      return {
        x: offscreen ? (dir === 1 ? rnd(-260, -40) : width + rnd(40, 260)) : rnd(0, width),
        y: height * rnd(0.05, 0.3),
        scale: rnd(6, 13),
        dir,
        speed: rnd(52, 105),
        flap: Math.random() * Math.PI * 2,
        flapRate: rnd(7, 11)
      }
    }

    function spawnFirefly(): Firefly {
      return {
        x: rnd(0, width),
        y: height * rnd(0.72, 0.98),
        phase: Math.random() * Math.PI * 2,
        rate: rnd(0.7, 1.9),
        drift: rnd(-14, 14),
        radius: rnd(1.4, 2.6)
      }
    }

    // Each animal is drawn in a local frame where (0, 0) is between its feet
    // and -y is up, then scaled by `s` — so one set of proportions covers every
    // size and the caller only has to place and flip it.
    function drawRabbit(c: CanvasRenderingContext2D, s: number, gait: number, moving: boolean): void {
      const hop = moving ? Math.max(0, Math.sin(gait)) : 0
      c.translate(0, -hop * s * 0.5)
      const stretch = moving ? 1 + hop * 0.12 : 1

      // hind legs (stretched out behind mid-hop)
      c.fillStyle = '#6f5947'
      c.beginPath()
      c.ellipse(-s * 0.28, -s * 0.16, s * 0.22 * stretch, s * 0.15, hop * 0.4, 0, Math.PI * 2)
      c.fill()
      c.beginPath()
      c.ellipse(s * 0.22, -s * 0.12, s * 0.13, s * 0.11, 0, 0, Math.PI * 2)
      c.fill()

      // body
      c.fillStyle = '#8a7361'
      c.beginPath()
      c.ellipse(0, -s * 0.42, s * 0.48 * stretch, s * 0.33, moving ? -hop * 0.12 : 0, 0, Math.PI * 2)
      c.fill()
      // pale belly
      c.fillStyle = 'rgba(242, 236, 226, 0.5)'
      c.beginPath()
      c.ellipse(0, -s * 0.28, s * 0.34, s * 0.14, 0, 0, Math.PI * 2)
      c.fill()

      // tail puff
      c.fillStyle = '#f2ece2'
      c.beginPath()
      c.arc(-s * 0.48, -s * 0.46, s * 0.13, 0, Math.PI * 2)
      c.fill()

      // head
      c.fillStyle = '#8a7361'
      c.beginPath()
      c.ellipse(s * 0.42, -s * 0.68, s * 0.24, s * 0.21, 0, 0, Math.PI * 2)
      c.fill()

      // ears — laid back a little when hopping, upright when still
      const earLean = moving ? 0.5 + hop * 0.5 : 0.12
      for (const off of [-0.06, 0.08]) {
        c.save()
        c.translate(s * (0.42 + off), -s * 0.84)
        c.rotate(-0.25 + earLean)
        c.fillStyle = '#8a7361'
        c.beginPath()
        c.ellipse(0, -s * 0.2, s * 0.07, s * 0.24, 0, 0, Math.PI * 2)
        c.fill()
        c.fillStyle = '#c99f95'
        c.beginPath()
        c.ellipse(0, -s * 0.2, s * 0.035, s * 0.17, 0, 0, Math.PI * 2)
        c.fill()
        c.restore()
      }

      // eye + nose
      c.fillStyle = '#20160f'
      c.beginPath()
      c.arc(s * 0.5, -s * 0.72, s * 0.045, 0, Math.PI * 2)
      c.fill()
      c.fillStyle = '#d98f96'
      c.beginPath()
      c.arc(s * 0.64, -s * 0.63, s * 0.035, 0, Math.PI * 2)
      c.fill()
    }

    function drawFox(c: CanvasRenderingContext2D, s: number, gait: number, moving: boolean): void {
      const swing = moving ? Math.sin(gait) : 0
      const swing2 = moving ? Math.sin(gait + Math.PI * 0.6) : 0
      const bounce = moving ? Math.abs(Math.sin(gait)) * s * 0.05 : 0
      c.translate(0, -bounce)

      // legs first so they sit behind the body
      c.strokeStyle = '#3b2a20'
      c.lineWidth = s * 0.09
      c.lineCap = 'round'
      const legPairs: [number, number][] = [
        [-s * 0.3, swing],
        [-s * 0.22, swing2],
        [s * 0.28, swing2],
        [s * 0.36, swing]
      ]
      for (const [lx, sw] of legPairs) {
        c.beginPath()
        c.moveTo(lx, -s * 0.34)
        c.lineTo(lx + sw * s * 0.16, 0)
        c.stroke()
      }

      // Bushy tail arcing up and back — it lifts a little with each stride
      // rather than dragging along the floor.
      const tailLift = moving ? swing * 0.14 : 0
      const tipX = -s * (1.0 + tailLift * 0.15)
      const tipY = -s * (0.72 + tailLift)
      c.fillStyle = '#c96b2b'
      c.beginPath()
      c.moveTo(-s * 0.38, -s * 0.56)
      c.quadraticCurveTo(-s * 0.82, -s * (0.32 + tailLift), tipX, tipY)
      c.quadraticCurveTo(-s * 0.72, -s * (0.62 + tailLift), -s * 0.34, -s * 0.4)
      c.closePath()
      c.fill()
      c.fillStyle = '#f7e6d2'
      c.beginPath()
      c.arc(tipX, tipY, s * 0.1, 0, Math.PI * 2)
      c.fill()

      // body
      c.fillStyle = '#d2762f'
      c.beginPath()
      c.ellipse(0, -s * 0.5, s * 0.5, s * 0.24, 0, 0, Math.PI * 2)
      c.fill()
      // pale chest/underside, kept narrow so it reads as marking not a blob
      c.fillStyle = '#f2ddc6'
      c.beginPath()
      c.ellipse(s * 0.08, -s * 0.38, s * 0.26, s * 0.06, 0, 0, Math.PI * 2)
      c.fill()

      // head + pointed snout
      c.fillStyle = '#d2762f'
      c.beginPath()
      c.ellipse(s * 0.5, -s * 0.66, s * 0.2, s * 0.17, 0, 0, Math.PI * 2)
      c.fill()
      c.beginPath()
      c.moveTo(s * 0.58, -s * 0.72)
      c.lineTo(s * 0.86, -s * 0.6)
      c.lineTo(s * 0.58, -s * 0.54)
      c.closePath()
      c.fill()
      // ears
      c.fillStyle = '#a1521d'
      for (const ox of [0.38, 0.56]) {
        c.beginPath()
        c.moveTo(s * ox, -s * 0.78)
        c.lineTo(s * (ox + 0.06), -s * 1.0)
        c.lineTo(s * (ox + 0.14), -s * 0.76)
        c.closePath()
        c.fill()
      }
      // eye + nose
      c.fillStyle = '#20160f'
      c.beginPath()
      c.arc(s * 0.55, -s * 0.7, s * 0.04, 0, Math.PI * 2)
      c.arc(s * 0.86, -s * 0.6, s * 0.045, 0, Math.PI * 2)
      c.fill()
    }

    function drawDeer(c: CanvasRenderingContext2D, s: number, gait: number, moving: boolean): void {
      const swing = moving ? Math.sin(gait) : 0
      const swing2 = moving ? Math.sin(gait + Math.PI) : 0

      c.strokeStyle = '#7d5533'
      c.lineWidth = s * 0.055
      c.lineCap = 'round'
      const legs: [number, number][] = [
        [-s * 0.3, swing],
        [-s * 0.22, swing2 * 0.7],
        [s * 0.24, swing2],
        [s * 0.32, swing * 0.7]
      ]
      for (const [lx, sw] of legs) {
        c.beginPath()
        c.moveTo(lx, -s * 0.45)
        c.quadraticCurveTo(lx + sw * s * 0.06, -s * 0.24, lx + sw * s * 0.13, 0)
        c.stroke()
      }

      // body
      c.fillStyle = '#a0714a'
      c.beginPath()
      c.ellipse(0, -s * 0.58, s * 0.44, s * 0.2, 0, 0, Math.PI * 2)
      c.fill()
      // short tail
      c.beginPath()
      c.ellipse(-s * 0.44, -s * 0.62, s * 0.07, s * 0.1, 0.3, 0, Math.PI * 2)
      c.fill()

      // Neck sweeping up to the head, dipping when grazing. The dip is
      // deliberately shallow — a full head-to-the-floor pose swings the antlers
      // down with it and reads as a scribble at this size.
      const graze = moving ? 0 : 1
      const headX = s * (0.5 + graze * 0.12)
      const headY = -s * (0.95 - graze * 0.46)
      c.strokeStyle = '#a0714a'
      c.lineWidth = s * 0.15
      c.beginPath()
      c.moveTo(s * 0.3, -s * 0.62)
      c.quadraticCurveTo(s * 0.46, -s * (0.82 - graze * 0.26), headX, headY)
      c.stroke()

      // head + muzzle
      c.fillStyle = '#a0714a'
      c.save()
      c.translate(headX, headY)
      c.rotate(graze * 0.5)
      c.beginPath()
      c.ellipse(0, 0, s * 0.16, s * 0.1, 0, 0, Math.PI * 2)
      c.fill()
      c.fillStyle = '#8a5d3b'
      c.beginPath()
      c.ellipse(s * 0.16, s * 0.02, s * 0.07, s * 0.06, 0, 0, Math.PI * 2)
      c.fill()
      // ear
      c.fillStyle = '#a0714a'
      c.beginPath()
      c.ellipse(-s * 0.1, -s * 0.11, s * 0.05, s * 0.08, -0.4, 0, Math.PI * 2)
      c.fill()
      // eye
      c.fillStyle = '#20160f'
      c.beginPath()
      c.arc(s * 0.05, -s * 0.02, s * 0.028, 0, Math.PI * 2)
      c.fill()
      // antlers — a forked pair of pale tines, kept short so they stay legible
      c.strokeStyle = '#d9c7a7'
      c.lineWidth = s * 0.038
      c.lineCap = 'round'
      for (const sgn of [-1, 1]) {
        const bx = s * 0.03 * sgn
        c.beginPath()
        c.moveTo(bx, -s * 0.08)
        c.lineTo(bx - s * 0.05, -s * 0.26)
        c.moveTo(bx - s * 0.035, -s * 0.17)
        c.lineTo(bx + s * 0.07, -s * 0.23)
        c.moveTo(bx - s * 0.05, -s * 0.26)
        c.lineTo(bx - s * 0.14, -s * 0.3)
        c.stroke()
      }
      c.restore()
    }

    const DRAW: Record<Species, (c: CanvasRenderingContext2D, s: number, g: number, m: boolean) => void> = {
      rabbit: drawRabbit,
      fox: drawFox,
      deer: drawDeer
    }

    function drawCritter(cr: Critter): void {
      const moving = cr.rest <= 0
      ctx!.save()
      // A soft contact shadow keeps them planted on the dark forest floor.
      ctx!.globalAlpha = 0.28
      ctx!.fillStyle = '#04140a'
      ctx!.beginPath()
      ctx!.ellipse(cr.x, cr.y + 1, cr.scale * 0.5, cr.scale * 0.09, 0, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.globalAlpha = 1

      ctx!.translate(cr.x, cr.y)
      ctx!.scale(cr.dir, 1)
      DRAW[cr.species](ctx!, cr.scale, cr.gait, moving)
      ctx!.restore()
    }

    function drawBird(b: Bird): void {
      const s = b.scale
      const beat = Math.sin(b.flap)
      ctx!.save()
      ctx!.translate(b.x, b.y)
      ctx!.scale(b.dir, 1)
      ctx!.globalAlpha = 0.55
      ctx!.strokeStyle = '#22402f'
      ctx!.lineWidth = Math.max(1.2, s * 0.17)
      ctx!.lineCap = 'round'
      // Two wing strokes whose tips rise and fall — a distant bird silhouette
      // reads entirely from the wing angle.
      ctx!.beginPath()
      ctx!.moveTo(-s, -beat * s * 0.62)
      ctx!.quadraticCurveTo(-s * 0.45, beat * s * 0.16, 0, 0)
      ctx!.quadraticCurveTo(s * 0.45, beat * s * 0.16, s, -beat * s * 0.62)
      ctx!.stroke()
      ctx!.restore()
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

      ;[sceneBack, sceneFront] = buildScene()

      const leafCount = Math.max(20, Math.min(64, Math.round(width / 24)))
      leaves = Array.from({ length: leafCount }, () => spawnLeaf(false))

      // One deer plus a handful of small animals — sized to the window so a
      // narrow window doesn't get a crowded floor.
      const smallCount = Math.max(3, Math.min(6, Math.round(width / 380)))
      const roster: Species[] = ['deer']
      for (let i = 0; i < smallCount; i++) roster.push(i % 2 === 0 ? 'rabbit' : 'fox')
      critters = roster.map((sp) => spawnCritter(sp, false))

      birds = Array.from({ length: Math.max(4, Math.min(10, Math.round(width / 220))) }, () => spawnBird(false))
      fireflies = Array.from({ length: Math.max(8, Math.min(20, Math.round(width / 110))) }, spawnFirefly)
    }

    function onResize(): void {
      const dpr = Math.min(window.devicePixelRatio || 1, 2)
      width = window.innerWidth
      height = window.innerHeight
      canvas!.width = width * dpr
      canvas!.height = height * dpr
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)
      // Regrowing the whole treeline on every resize event stalls a window
      // drag; stretch the cached scene until the window settles.
      window.clearTimeout(resizeTimer)
      resizeTimer = window.setTimeout(build, 140)
    }

    function drawLeaf(l: Leaf): void {
      ctx!.save()
      ctx!.translate(l.x, l.y)
      ctx!.rotate(l.rot)
      // A wobbling horizontal scale makes each leaf tumble as if catching the
      // air, instead of spinning like a flat coin.
      ctx!.scale(Math.cos(l.swayPhase) * l.flip, 1)
      ctx!.globalAlpha = 0.85
      const s = l.size
      ctx!.fillStyle = l.color
      ctx!.beginPath()
      ctx!.moveTo(0, -s)
      ctx!.quadraticCurveTo(s * 0.82, -s * 0.15, 0, s)
      ctx!.quadraticCurveTo(-s * 0.82, -s * 0.15, 0, -s)
      ctx!.closePath()
      ctx!.fill()
      // center vein
      ctx!.strokeStyle = 'rgba(255,255,255,0.35)'
      ctx!.lineWidth = Math.max(0.6, s * 0.08)
      ctx!.beginPath()
      ctx!.moveTo(0, -s * 0.82)
      ctx!.lineTo(0, s * 0.82)
      ctx!.stroke()
      ctx!.restore()
    }

    function updateCritters(dt: number): void {
      for (const cr of critters) {
        if (cr.rest > 0) {
          cr.rest -= dt
          continue
        }
        cr.nextRest -= dt
        if (cr.nextRest <= 0) {
          // Stop to graze/sniff, and sometimes turn around before moving on.
          cr.rest = rnd(1.2, 3.4)
          cr.nextRest = rnd(3, 8)
          if (Math.random() < 0.4) cr.dir = (cr.dir * -1) as 1 | -1
          continue
        }
        cr.x += cr.speed * cr.dir * dt
        // Rabbits hop (one bound per cycle); the others take smooth strides.
        cr.gait += dt * (cr.species === 'rabbit' ? 7.5 : cr.speed / cr.scale * 2.4)
        const margin = cr.scale * 1.6
        if (cr.x < -margin || cr.x > width + margin) {
          Object.assign(cr, spawnCritter(cr.species, true))
        }
      }
    }

    function tick(now: number): void {
      const elapsed = (now - startTime) / 1000
      const dt = Math.min(0.05, (now - lastTime) / 1000)
      lastTime = now

      ctx!.clearRect(0, 0, width, height)

      // Birds fly before the treeline is blitted, so treetops occlude them and
      // they read as flying beyond the forest rather than in front of it.
      for (const b of birds) {
        b.x += b.speed * b.dir * dt
        b.flap += dt * b.flapRate
        b.y += Math.sin(elapsed * 0.6 + b.x * 0.004) * 6 * dt
        if (b.dir === 1 ? b.x > width + 60 : b.x < -60) Object.assign(b, spawnBird(true))
        drawBird(b)
      }

      if (sceneBack) ctx!.drawImage(sceneBack, 0, 0, width, height)

      // Ground animals walk in front of the far treeline but BEHIND the whole
      // near row, which is blitted after them — so a fox passing a log is
      // occluded by the log and by the foliage above it, instead of appearing to
      // stand on top of either. Painted far-to-near amongst themselves.
      updateCritters(dt)
      for (const cr of [...critters].sort((a, b) => a.y - b.y)) drawCritter(cr)

      if (sceneFront) ctx!.drawImage(sceneFront, 0, 0, width, height)

      // Fireflies hover in the understory, in front of the near trunks.
      for (const f of fireflies) {
        f.phase += dt * f.rate
        f.x += Math.sin(f.phase * 0.7) * f.drift * dt
        f.y += Math.cos(f.phase) * 6 * dt
        const glow = 0.25 + 0.75 * Math.max(0, Math.sin(f.phase * 1.6))
        ctx!.globalAlpha = glow * 0.85
        ctx!.fillStyle = '#f4f18a'
        ctx!.beginPath()
        ctx!.arc(f.x, f.y, f.radius, 0, Math.PI * 2)
        ctx!.fill()
        ctx!.globalAlpha = glow * 0.18
        ctx!.beginPath()
        ctx!.arc(f.x, f.y, f.radius * 3.4, 0, Math.PI * 2)
        ctx!.fill()
      }
      ctx!.globalAlpha = 1

      const wind = Math.sin(elapsed * 0.35) * 0.6 + 0.4 // gentle gusts
      for (const l of leaves) {
        l.swayPhase += dt * 2.2
        l.y += l.fall * dt
        l.x += Math.sin(l.swayPhase) * l.sway * dt + wind * 18 * dt
        l.rot += l.spin + wind * 0.008
        if (l.y > height + 30 || l.x > width + 40) {
          Object.assign(l, spawnLeaf(true))
        }
        drawLeaf(l)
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

export const forest: Gradient = {
  id: 'forest',
  name: 'Forest 🌲',
  stops: ['#22c55e', '#0ea5e9'],
  contrast: '#ffffff',
  kind: 'effect',
  decoration: 'forest',
  unlockedBy: 'tasks-1',
  cardTint: '#cdf0d9',
  Decoration: ForestDecoration
}
