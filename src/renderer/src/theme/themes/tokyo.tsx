import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'

// Tokyo Tower seen straight down a Minato-ku avenue at night — the classic
// long-exposure shot. Everything is built in ONE-POINT PERSPECTIVE around a
// vanishing point at the end of the street: the tower stands centred on it,
// buildings recede along both kerbs, lane markings and crosswalk converge, and
// car light trails streak toward and away from the camera.
//
// The scene splits into a STATIC layer and an ANIMATED one, which is what keeps
// it cheap. Buildings, their several hundred perspective-projected windows, the
// tower lattice, the road and its markings never change, so they're painted
// once into an offscreen canvas per resize. Each frame then blits that bitmap
// and draws only what moves: light trails, lit windows that flicker, the tower
// beacon, lamp flares and the traffic signals.

// ---------------------------------------------------------------------------
// Perspective
//
// World space: x is across the street (0 = centre line, ±1 ≈ kerb), y is height
// above the road, z is distance from the camera. Screen projection is the
// standard pinhole divide, p = FOCAL / (FOCAL + z), so p is 1 at the camera and
// falls toward 0 at the horizon. Every position and size in the scene gets
// multiplied by its own p, which is what makes the whole street converge.
// ---------------------------------------------------------------------------

const VP_Y = 0.6 // vanishing point / horizon, as a fraction of viewport height
const FOCAL = 1
const X_SCALE = 0.55 // world x=1 maps to 55% of the viewport width at the camera
const Y_SCALE = 0.62
const Z_NEAR = 0.32 // nearest building; below this they'd tower absurdly
const Z_FAR = 16
const MAX_DPR = 2

const VERTICAL_SIGNS = ['ラーメン', '居酒屋', 'カラオケ', '寿司', '喫茶', '焼肉']

const NEON_COLORS = ['#ff3d8b', '#35e6ff', '#ffd166', '#6bff9e', '#ff5a5a']

// Tokyo offices skew cold white/blue after dark, flats warm amber.
const WINDOW_COLORS = ['#ffd89b', '#e8f2ff', '#bcd8ff', '#fff0d0', '#9fc4ef']

type Rng = () => number

/** Deterministic PRNG (LCG). The city must be reproducible: the static bitmap
 * is painted once and the animated layer draws over it every frame, so both
 * have to agree on exactly where every window sits. */
function makeRng(seed: number): Rng {
  let state = seed >>> 0
  return () => {
    state = (state * 1664525 + 1013904223) >>> 0
    return state / 4294967296
  }
}

function pick<T>(rng: Rng, items: T[]): T {
  return items[Math.floor(rng() * items.length)]
}

type Projection = {
  vpX: number
  vpY: number
  width: number
  height: number
}

function persp(z: number): number {
  return FOCAL / (FOCAL + z)
}

/** Screen y of the road surface at depth z. */
function groundY(proj: Projection, p: number): number {
  return proj.vpY + (proj.height - proj.vpY) * p
}

function screenX(proj: Projection, worldX: number, p: number): number {
  return proj.vpX + worldX * p * proj.width * X_SCALE
}

/** Screen y of a point `worldY` above the road at depth z. */
function screenY(proj: Projection, worldY: number, p: number): number {
  return groundY(proj, p) - worldY * p * proj.height * Y_SCALE
}

type Win = { pts: [number, number][]; color: string; alpha: number }

type Wall = {
  /** Street-facing wall as a quad, near edge first. */
  quad: [number, number][]
  fill: string
  windows: Win[]
  flickerWindows: Win[]
  /** Depth of the near edge — used for painter's-algorithm ordering. */
  z: number
}

type Sign = { x: number; y: number; size: number; text: string; color: string; phase: number; flickerAt: number; flickerFor: number }

type Lamp = { x: number; y: number; scale: number; warm: boolean }

type Signal = { x: number; y: number; scale: number; phase: number }

type Trail = {
  lane: number
  z: number
  len: number
  speed: number
  /** Toward the camera (oncoming headlights) or away (taillights). */
  incoming: boolean
  width: number
  bright: number
}

type Scene = {
  proj: Projection
  walls: Wall[]
  signs: Sign[]
  lamps: Lamp[]
  signals: Signal[]
  trails: Trail[]
  stars: { x: number; y: number; r: number; phase: number }[]
  beacons: { x: number; y: number; phase: number }[]
  tower: { x: number; baseY: number; height: number; halfWidth: number }
  crosswalk: number[]
}

/** One building: a street-facing wall running from z0 to z1 along the kerb,
 * projected into a quad, with its window grid projected the same way so the
 * rows converge with the wall. */
function buildWall(rng: Rng, proj: Projection, side: number, z0: number, z1: number, worldHeight: number): Wall {
  const kerb = 1.06 * side
  const p0 = persp(z0)
  const p1 = persp(z1)

  const quad: [number, number][] = [
    [screenX(proj, kerb, p0), groundY(proj, p0)],
    [screenX(proj, kerb, p0), screenY(proj, worldHeight, p0)],
    [screenX(proj, kerb, p1), screenY(proj, worldHeight, p1)],
    [screenX(proj, kerb, p1), groundY(proj, p1)]
  ]

  // Facades darken with distance — aerial perspective, and it stops the far end
  // of the street reading as a flat wall of identical blocks.
  const shade = Math.round(10 + Math.min(1, z0 / Z_FAR) * 26)
  const wall: Wall = {
    quad,
    fill: `rgb(${shade + 4}, ${shade + 8}, ${shade + 24})`,
    windows: [],
    flickerWindows: [],
    z: z0
  }

  const floorH = 0.16
  const bayZ = (z1 - z0) / Math.max(2, Math.round((z1 - z0) / 0.26))
  for (let wy = floorH * 0.9; wy < worldHeight - floorH * 0.4; wy += floorH) {
    for (let wz = z0 + bayZ * 0.35; wz < z1 - bayZ * 0.35; wz += bayZ) {
      if (rng() > 0.62) continue
      const pa = persp(wz)
      const pb = persp(wz + bayZ * 0.55)
      const win: Win = {
        pts: [
          [screenX(proj, kerb, pa), screenY(proj, wy, pa)],
          [screenX(proj, kerb, pb), screenY(proj, wy, pb)],
          [screenX(proj, kerb, pb), screenY(proj, wy + floorH * 0.62, pb)],
          [screenX(proj, kerb, pa), screenY(proj, wy + floorH * 0.62, pa)]
        ],
        color: pick(rng, WINDOW_COLORS),
        alpha: 0.35 + rng() * 0.55
      }
      // ~7% are held back for the animated layer, so the city has a pulse —
      // someone is always still at their desk.
      if (rng() < 0.07) wall.flickerWindows.push(win)
      else wall.windows.push(win)
    }
  }

  return wall
}

function buildScene(width: number, height: number): Scene {
  const rng = makeRng(0x70c1a0 ^ (Math.round(width) * 31) ^ (Math.round(height) * 17))
  const proj: Projection = { vpX: width * 0.5, vpY: height * VP_Y, width, height }

  // --- Buildings down both kerbs -------------------------------------------
  const walls: Wall[] = []
  const signs: Sign[] = []
  for (const side of [-1, 1]) {
    let z = Z_NEAR
    while (z < Z_FAR) {
      const depth = 0.5 + rng() * 1.5
      const z1 = z + depth
      // Nearer blocks are the tall ones flanking the camera; further along the
      // street they settle down so the tower keeps the skyline to itself.
      const tall = 1.5 + rng() * 1.4
      const low = 0.7 + rng() * 0.7
      const worldHeight = z < 3 ? tall : low + rng() * 0.5
      walls.push(buildWall(rng, proj, side, z, z1, worldHeight))

      // A little vertical signage on the closest facades, where it's legible.
      if (z < 2.6 && rng() < 0.5) {
        const p = persp(z + depth * 0.4)
        signs.push({
          x: screenX(proj, 1.03 * side, p),
          y: screenY(proj, worldHeight * (0.35 + rng() * 0.3), p),
          size: Math.max(8, 26 * p),
          text: pick(rng, VERTICAL_SIGNS),
          color: pick(rng, NEON_COLORS),
          phase: rng() * Math.PI * 2,
          flickerAt: 2500 + rng() * 9000,
          flickerFor: 0
        })
      }
      z = z1 + 0.06 + rng() * 0.2
    }
  }
  // Far walls first so nearer ones paint over them.
  walls.sort((a, b) => b.z - a.z)

  // --- Street furniture -----------------------------------------------------
  const lamps: Lamp[] = []
  for (const side of [-1, 1]) {
    for (let z = 0.55; z < 11; z *= 1.42) {
      const p = persp(z)
      lamps.push({
        x: screenX(proj, 0.95 * side, p),
        y: screenY(proj, 0.34, p),
        scale: p,
        warm: rng() < 0.7
      })
    }
  }

  const signals: Signal[] = []
  for (const side of [-1, 1]) {
    for (const z of [1.5, 4.2]) {
      const p = persp(z)
      signals.push({ x: screenX(proj, 0.86 * side, p), y: screenY(proj, 0.5, p), scale: p, phase: rng() * 6 })
    }
  }

  // --- Traffic --------------------------------------------------------------
  // Left carriageway heads away (taillights), right comes toward us (headlights).
  const trails: Trail[] = []
  for (let i = 0; i < 26; i++) {
    const incoming = i % 2 === 0
    const lane = incoming ? 0.16 + rng() * 0.62 : -(0.16 + rng() * 0.62)
    trails.push({
      lane,
      z: Z_NEAR + rng() * (Z_FAR - Z_NEAR),
      len: 0.5 + rng() * 2.2,
      speed: 0.9 + rng() * 2.2,
      incoming,
      width: 0.6 + rng() * 0.9,
      bright: 0.5 + rng() * 0.5
    })
  }

  const stars = Array.from({ length: 70 }, () => ({
    x: rng() * width,
    y: rng() * height * 0.4,
    r: 0.4 + rng() * 1.0,
    phase: rng() * Math.PI * 2
  }))

  // Tower: centred on the vanishing point, standing behind the street. 0.56 is
  // load-bearing — at 0.66 the antenna tip projects above y=0 and gets clipped,
  // and the tip being visible is most of what makes the silhouette read.
  const towerHeight = height * 0.56
  const tower = {
    x: proj.vpX,
    baseY: proj.vpY + height * 0.02,
    height: towerHeight,
    halfWidth: towerHeight * 0.15
  }

  // Warning lights on the tallest near blocks.
  const beacons = [
    { x: width * 0.12, y: height * 0.1, phase: rng() * 6 },
    { x: width * 0.88, y: height * 0.16, phase: rng() * 6 }
  ]

  // Crosswalk stripe positions, in world z, right in front of the camera.
  const crosswalk = [0.1, 0.145, 0.195, 0.25, 0.315, 0.39]

  return { proj, walls, signs, lamps, signals, trails, stars, beacons, tower, crosswalk }
}

function polygon(ctx: CanvasRenderingContext2D, pts: [number, number][]): void {
  ctx.beginPath()
  ctx.moveTo(pts[0][0], pts[0][1])
  for (let i = 1; i < pts.length; i++) ctx.lineTo(pts[i][0], pts[i][1])
  ctx.closePath()
}

/**
 * Tokyo Tower. Deliberately not a plain triangle — the silhouette people
 * recognise comes from the specific profile: legs that flare out and arch at
 * the base, a fast taper to the big main observation deck, a slimmer shaft to
 * the small upper deck, then the thin antenna mast above it.
 */
function paintTower(ctx: CanvasRenderingContext2D, tower: Scene['tower']): void {
  const { x, baseY, height, halfWidth } = tower
  const yAt = (t: number): number => baseY - height * t

  // Width profile keyed to the real thing's proportions.
  const widthAt = (t: number): number => {
    if (t >= 0.86) return halfWidth * 0.035 // antenna mast
    if (t >= 0.62) return halfWidth * (0.16 - (t - 0.62) * 0.36) // upper shaft
    return halfWidth * Math.pow(1 - t / 0.72, 1.55) * 1.02 // flared lower body
  }

  const steel = ctx.createLinearGradient(0, yAt(1), 0, baseY)
  steel.addColorStop(0, '#ffd98a')
  steel.addColorStop(0.35, '#ffb03a')
  steel.addColorStop(0.75, '#ff8a1e')
  steel.addColorStop(1, '#e2560f')

  // Solid core first, so the lattice reads as a mass rather than a wireframe.
  ctx.globalAlpha = 0.32
  ctx.fillStyle = steel
  ctx.beginPath()
  for (let i = 0; i <= 60; i++) {
    const t = i / 60
    const px = x - widthAt(t)
    if (i === 0) ctx.moveTo(px, yAt(t))
    else ctx.lineTo(px, yAt(t))
  }
  for (let i = 60; i >= 0; i--) {
    const t = i / 60
    ctx.lineTo(x + widthAt(t), yAt(t))
  }
  ctx.closePath()
  ctx.fill()
  ctx.globalAlpha = 1

  ctx.strokeStyle = steel
  ctx.lineWidth = Math.max(1, height * 0.004)
  for (const side of [-1, 1]) {
    ctx.beginPath()
    for (let i = 0; i <= 60; i++) {
      const t = i / 60
      const px = x + side * widthAt(t)
      if (i === 0) ctx.moveTo(px, yAt(t))
      else ctx.lineTo(px, yAt(t))
    }
    ctx.stroke()
  }

  // Lattice: an X per bay plus its horizontal tie. Bays get shorter toward the
  // top, matching how the real structure's bracing tightens as it narrows.
  ctx.lineWidth = Math.max(0.5, height * 0.0016)
  ctx.globalAlpha = 0.85
  const bays = 30
  for (let i = 0; i < bays; i++) {
    const t0 = (i / bays) * 0.86
    const t1 = ((i + 1) / bays) * 0.86
    const y0 = yAt(t0)
    const y1 = yAt(t1)
    const w0 = widthAt(t0)
    const w1 = widthAt(t1)
    ctx.beginPath()
    ctx.moveTo(x - w0, y0)
    ctx.lineTo(x + w1, y1)
    ctx.moveTo(x + w0, y0)
    ctx.lineTo(x - w1, y1)
    ctx.moveTo(x - w1, y1)
    ctx.lineTo(x + w1, y1)
    ctx.stroke()
  }
  ctx.globalAlpha = 1

  // The arch between the legs at ground level.
  ctx.lineWidth = Math.max(1, height * 0.005)
  ctx.beginPath()
  ctx.moveTo(x - halfWidth * 0.98, baseY)
  ctx.quadraticCurveTo(x, baseY - height * 0.17, x + halfWidth * 0.98, baseY)
  ctx.stroke()

  // Observation decks.
  const deck = (t: number, widthMul: number, thickness: number, color: string): void => {
    const w = widthAt(t) * widthMul
    const y = yAt(t)
    ctx.fillStyle = color
    ctx.fillRect(x - w, y - thickness / 2, w * 2, thickness)
    // Lit window band across the deck face.
    ctx.fillStyle = 'rgba(255, 240, 200, 0.85)'
    ctx.fillRect(x - w, y - thickness * 0.16, w * 2, Math.max(0.8, thickness * 0.3))
  }
  deck(0.52, 2.1, Math.max(4, height * 0.022), '#ff9a2e')
  deck(0.78, 2.4, Math.max(2.5, height * 0.012), '#ffb457')

  // Antenna above the top deck.
  ctx.strokeStyle = '#ffd08a'
  ctx.lineWidth = Math.max(1, height * 0.0035)
  ctx.beginPath()
  ctx.moveTo(x, yAt(0.86))
  ctx.lineTo(x, yAt(1.02))
  ctx.stroke()

  // Warm bloom around the whole structure — it floods a lot of light.
  const glow = ctx.createRadialGradient(x, yAt(0.45), 0, x, yAt(0.45), height * 0.55)
  glow.addColorStop(0, 'rgba(255, 160, 60, 0.16)')
  glow.addColorStop(1, 'rgba(255, 160, 60, 0)')
  ctx.fillStyle = glow
  ctx.beginPath()
  ctx.arc(x, yAt(0.45), height * 0.55, 0, Math.PI * 2)
  ctx.fill()
}

/** Everything that never moves, painted once per resize. */
function paintStatic(ctx: CanvasRenderingContext2D, scene: Scene): void {
  const { proj } = scene
  const { width, height, vpX, vpY } = proj
  ctx.clearRect(0, 0, width, height)

  // Sky glow pooling above the far end of the street.
  const glow = ctx.createRadialGradient(vpX, vpY, 0, vpX, vpY, height * 0.6)
  glow.addColorStop(0, 'rgba(120, 170, 235, 0.2)')
  glow.addColorStop(0.5, 'rgba(70, 110, 190, 0.09)')
  glow.addColorStop(1, 'rgba(70, 110, 190, 0)')
  ctx.fillStyle = glow
  ctx.fillRect(0, 0, width, height)

  // Distant blocks clustered around the vanishing point, behind the tower.
  const far = makeRng(99)
  ctx.fillStyle = '#0d1a35'
  for (let i = 0; i < 26; i++) {
    const bw = width * (0.012 + far() * 0.03)
    const bh = height * (0.02 + far() * 0.075)
    const bx = vpX + (far() - 0.5) * width * 0.62
    ctx.fillRect(bx, vpY - bh, bw, bh)
    ctx.fillStyle = 'rgba(190, 214, 255, 0.5)'
    for (let w = 0; w < 5; w++) {
      if (far() < 0.5) continue
      ctx.fillRect(bx + far() * bw * 0.8, vpY - bh + far() * bh * 0.85, 1.1, 1.4)
    }
    ctx.fillStyle = '#0d1a35'
  }

  paintTower(ctx, scene.tower)

  // Road surface, as a trapezoid narrowing to the vanishing point.
  const pNear = persp(0)
  const road = ctx.createLinearGradient(0, vpY, 0, height)
  road.addColorStop(0, '#16203c')
  road.addColorStop(0.4, '#10152a')
  road.addColorStop(1, '#0a0d1c')
  ctx.fillStyle = road
  polygon(ctx, [
    [screenX(proj, -1.02, persp(Z_FAR)), groundY(proj, persp(Z_FAR))],
    [screenX(proj, 1.02, persp(Z_FAR)), groundY(proj, persp(Z_FAR))],
    [screenX(proj, 1.02, pNear), groundY(proj, pNear)],
    [screenX(proj, -1.02, pNear), groundY(proj, pNear)]
  ])
  ctx.fill()

  // Kerbs and lane markings, all converging on the vanishing point.
  ctx.strokeStyle = 'rgba(220, 232, 255, 0.28)'
  ctx.lineWidth = 1.2
  for (const lx of [-1.02, 1.02]) {
    ctx.beginPath()
    ctx.moveTo(screenX(proj, lx, pNear), groundY(proj, pNear))
    ctx.lineTo(vpX, vpY)
    ctx.stroke()
  }

  // Dashed lane dividers — dash length scales with p, so they foreshorten.
  ctx.strokeStyle = 'rgba(230, 238, 255, 0.34)'
  for (const lx of [-0.68, -0.34, 0.34, 0.68]) {
    for (let z = 0.15; z < Z_FAR; z *= 1.26) {
      const pa = persp(z)
      const pb = persp(z * 1.13)
      ctx.lineWidth = Math.max(0.4, 3 * pa)
      ctx.beginPath()
      ctx.moveTo(screenX(proj, lx, pa), groundY(proj, pa))
      ctx.lineTo(screenX(proj, lx, pb), groundY(proj, pb))
      ctx.stroke()
    }
  }

  // Solid centre divider.
  ctx.strokeStyle = 'rgba(255, 236, 190, 0.4)'
  ctx.lineWidth = 1.4
  ctx.beginPath()
  ctx.moveTo(screenX(proj, 0, pNear), groundY(proj, pNear))
  ctx.lineTo(vpX, vpY)
  ctx.stroke()

  // Crosswalk in the immediate foreground.
  ctx.fillStyle = 'rgba(236, 244, 255, 0.72)'
  for (const z of scene.crosswalk) {
    const pa = persp(z)
    const pb = persp(z * 1.1)
    polygon(ctx, [
      [screenX(proj, -1.0, pa), groundY(proj, pa)],
      [screenX(proj, 1.0, pa), groundY(proj, pa)],
      [screenX(proj, 1.0, pb), groundY(proj, pb)],
      [screenX(proj, -1.0, pb), groundY(proj, pb)]
    ])
    ctx.fill()
  }

  // Buildings, far to near.
  for (const wall of scene.walls) {
    ctx.fillStyle = wall.fill
    polygon(ctx, wall.quad)
    ctx.fill()

    for (const win of wall.windows) {
      ctx.globalAlpha = win.alpha
      ctx.fillStyle = win.color
      polygon(ctx, win.pts)
      ctx.fill()
    }
    ctx.globalAlpha = 1
  }

  // Lamp posts (the glow itself is animated).
  ctx.strokeStyle = 'rgba(150, 168, 200, 0.5)'
  for (const lamp of scene.lamps) {
    ctx.lineWidth = Math.max(0.6, 3 * lamp.scale)
    ctx.beginPath()
    ctx.moveTo(lamp.x, lamp.y)
    ctx.lineTo(lamp.x, groundY(scene.proj, lamp.scale))
    ctx.stroke()
  }
}

/** A four-point starburst flare, like a street lamp shot at a small aperture. */
function flare(ctx: CanvasRenderingContext2D, x: number, y: number, r: number, color: string, alpha: number): void {
  ctx.save()
  ctx.globalAlpha = alpha
  const bloom = ctx.createRadialGradient(x, y, 0, x, y, r)
  bloom.addColorStop(0, color)
  bloom.addColorStop(0.35, color.replace(/[\d.]+\)$/, '0.35)'))
  bloom.addColorStop(1, color.replace(/[\d.]+\)$/, '0)'))
  ctx.fillStyle = bloom
  ctx.beginPath()
  ctx.arc(x, y, r, 0, Math.PI * 2)
  ctx.fill()

  ctx.strokeStyle = color
  ctx.lineWidth = Math.max(0.6, r * 0.05)
  ctx.globalAlpha = alpha * 0.6
  for (let i = 0; i < 4; i++) {
    const angle = (Math.PI / 4) * i
    const len = i % 2 === 0 ? r * 2.6 : r * 1.5
    ctx.beginPath()
    ctx.moveTo(x - Math.cos(angle) * len, y - Math.sin(angle) * len)
    ctx.lineTo(x + Math.cos(angle) * len, y + Math.sin(angle) * len)
    ctx.stroke()
  }
  ctx.restore()
}

function TokyoDecoration({ tint }: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    if (!canvas) return
    const ctx = canvas.getContext('2d')
    if (!ctx) return

    const dpr = Math.min(window.devicePixelRatio || 1, MAX_DPR)
    let width = 0
    let height = 0
    let scene: Scene | null = null
    let staticLayer: HTMLCanvasElement | null = null

    function resize(): void {
      width = window.innerWidth
      height = window.innerHeight
      canvas!.width = width * dpr
      canvas!.height = height * dpr
      canvas!.style.width = `${width}px`
      canvas!.style.height = `${height}px`
      ctx!.setTransform(dpr, 0, 0, dpr, 0, 0)

      scene = buildScene(width, height)

      staticLayer = document.createElement('canvas')
      staticLayer.width = width * dpr
      staticLayer.height = height * dpr
      const staticCtx = staticLayer.getContext('2d')
      if (staticCtx) {
        staticCtx.setTransform(dpr, 0, 0, dpr, 0, 0)
        paintStatic(staticCtx, scene)
      }
    }

    resize()
    window.addEventListener('resize', resize)

    let raf = 0
    let last = performance.now()

    function draw(time: number): void {
      const dt = Math.min(48, time - last)
      last = time
      if (!scene || !staticLayer) {
        raf = requestAnimationFrame(draw)
        return
      }
      const { proj } = scene

      ctx!.clearRect(0, 0, width, height)

      // Stars sit behind the city, so they go down before the bitmap.
      ctx!.fillStyle = '#dfe8ff'
      for (const star of scene.stars) {
        ctx!.globalAlpha = 0.16 + (Math.sin(time / 900 + star.phase) + 1) * 0.14
        ctx!.beginPath()
        ctx!.arc(star.x, star.y, star.r, 0, Math.PI * 2)
        ctx!.fill()
      }
      ctx!.globalAlpha = 1

      ctx!.drawImage(staticLayer, 0, 0, width, height)

      // --- Windows that blink ------------------------------------------------
      for (const wall of scene.walls) {
        for (const win of wall.flickerWindows) {
          const wave = Math.sin(time / 1500 + win.pts[0][0] * 0.06 + win.pts[0][1] * 0.04)
          if (wave < -0.15) continue
          ctx!.globalAlpha = win.alpha * Math.min(1, wave + 0.6)
          ctx!.fillStyle = win.color
          polygon(ctx!, win.pts)
          ctx!.fill()
        }
      }
      ctx!.globalAlpha = 1

      // --- Car light trails --------------------------------------------------
      // The signature of the reference shot. Each trail is a streak drawn from
      // z to z+len, so perspective narrows and fades it automatically as it
      // heads up the street.
      for (const trail of scene.trails) {
        trail.z += (trail.incoming ? -1 : 1) * trail.speed * (dt / 1000)
        if (trail.incoming && trail.z < 0.04) {
          trail.z = Z_FAR
          trail.lane = 0.16 + Math.random() * 0.62
        }
        if (!trail.incoming && trail.z > Z_FAR) {
          trail.z = 0.06
          trail.lane = -(0.16 + Math.random() * 0.62)
        }

        const pHead = persp(trail.z)
        const pTail = persp(trail.z + trail.len)
        const hx = screenX(proj, trail.lane, pHead)
        const hy = groundY(proj, pHead) - proj.height * 0.012 * pHead
        const tx = screenX(proj, trail.lane, pTail)
        const ty = groundY(proj, pTail) - proj.height * 0.012 * pTail

        const head = trail.incoming ? 'rgba(255, 246, 224, ' : 'rgba(255, 90, 70, '
        const streak = ctx!.createLinearGradient(tx, ty, hx, hy)
        streak.addColorStop(0, `${head}0)`)
        streak.addColorStop(1, `${head}${(0.85 * trail.bright).toFixed(2)})`)
        ctx!.strokeStyle = streak
        ctx!.lineCap = 'round'
        ctx!.lineWidth = Math.max(0.8, proj.height * 0.012 * pHead * trail.width)
        ctx!.beginPath()
        ctx!.moveTo(tx, ty)
        ctx!.lineTo(hx, hy)
        ctx!.stroke()

        // Softer, wider copy underneath — the bloom a long exposure picks up.
        ctx!.globalAlpha = 0.3
        ctx!.lineWidth = Math.max(1.5, proj.height * 0.03 * pHead * trail.width)
        ctx!.beginPath()
        ctx!.moveTo(tx, ty)
        ctx!.lineTo(hx, hy)
        ctx!.stroke()
        ctx!.globalAlpha = 1

        // Bright head, only once it's close enough to resolve.
        if (pHead > 0.25) {
          flare(ctx!, hx, hy, proj.height * 0.02 * pHead, trail.incoming ? 'rgba(255, 250, 230, 0.9)' : 'rgba(255, 90, 70, 0.9)', 0.8)
        }
      }

      // --- Street lamps ------------------------------------------------------
      for (const lamp of scene.lamps) {
        const shimmer = 0.85 + Math.sin(time / 1800 + lamp.x) * 0.08
        const color = lamp.warm ? 'rgba(255, 196, 110, 0.95)' : 'rgba(215, 235, 255, 0.9)'
        // Far lamps get a plain dot rather than a full starburst — at that size
        // the flare is a couple of pixels anyway, and it isn't worth a radial
        // gradient plus four strokes every frame.
        if (lamp.scale < 0.14) {
          ctx!.globalAlpha = shimmer * 0.5
          ctx!.fillStyle = color
          ctx!.beginPath()
          ctx!.arc(lamp.x, lamp.y, Math.max(1, proj.height * 0.02 * lamp.scale), 0, Math.PI * 2)
          ctx!.fill()
          ctx!.globalAlpha = 1
          continue
        }
        flare(
          ctx!,
          lamp.x,
          lamp.y,
          Math.max(6, proj.height * 0.05 * lamp.scale),
          color,
          Math.min(1, shimmer * Math.max(0.35, lamp.scale * 1.6))
        )
      }

      // --- Traffic signals ---------------------------------------------------
      for (const signal of scene.signals) {
        const r = Math.max(2, proj.height * 0.012 * signal.scale)
        ctx!.fillStyle = 'rgba(20, 26, 42, 0.9)'
        ctx!.fillRect(signal.x - r * 1.6, signal.y - r * 1.1, r * 3.2, r * 2.2)
        flare(ctx!, signal.x, signal.y, r * 2.4, 'rgba(40, 235, 200, 0.95)', 0.85)
      }

      // --- Tower beacon ------------------------------------------------------
      const beaconY = scene.tower.baseY - scene.tower.height * 1.02
      const towerPulse = (Math.sin(time / 900) + 1) / 2
      flare(ctx!, scene.tower.x, beaconY, Math.max(3, height * 0.012), 'rgba(255, 120, 90, 0.95)', 0.35 + towerPulse * 0.65)

      // --- Rooftop warning lights -------------------------------------------
      for (const beacon of scene.beacons) {
        const pulse = (Math.sin(time / 640 + beacon.phase) + 1) / 2
        if (pulse < 0.5) continue
        flare(ctx!, beacon.x, beacon.y, Math.max(2, height * 0.006), 'rgba(255, 70, 70, 0.95)', pulse)
      }

      // --- Neon signage ------------------------------------------------------
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      for (const sign of scene.signs) {
        sign.flickerAt -= dt
        if (sign.flickerAt <= 0) {
          sign.flickerFor = 90 + Math.random() * 200
          sign.flickerAt = 3500 + Math.random() * 11000
        }
        let intensity = 0.7 + Math.sin(time / 700 + sign.phase) * 0.12
        if (sign.flickerFor > 0) {
          sign.flickerFor -= dt
          intensity = Math.random() < 0.5 ? 0.08 : 0.95
        }

        const chars = [...sign.text]
        ctx!.globalAlpha = intensity * 0.2
        ctx!.fillStyle = sign.color
        ctx!.fillRect(
          sign.x - sign.size * 0.7,
          sign.y - sign.size * 0.7,
          sign.size * 1.4,
          chars.length * sign.size * 1.14 + sign.size * 0.45
        )
        ctx!.globalAlpha = intensity
        ctx!.shadowColor = sign.color
        ctx!.shadowBlur = 12 * intensity
        ctx!.font = `600 ${sign.size}px "Hiragino Sans", "Yu Gothic", "Noto Sans JP", "Meiryo", sans-serif`
        chars.forEach((char, index) => {
          ctx!.fillText(char, sign.x, sign.y + index * sign.size * 1.14)
        })
        ctx!.shadowBlur = 0
      }
      ctx!.globalAlpha = 1

      raf = requestAnimationFrame(draw)
    }

    raf = requestAnimationFrame(draw)

    return () => {
      cancelAnimationFrame(raf)
      window.removeEventListener('resize', resize)
    }
  }, [tint])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const tokyo: Gradient = {
  id: 'tokyo',
  name: 'Tokyo 🗼',
  // Tower amber and signal teal — the two colours that carry the reference shot.
  stops: ['#ffa62b', '#17c8d6'],
  contrast: '#ffffff',
  kind: 'effect',
  decoration: 'tokyo',
  unlockedBy: null,
  // Clear deep-blue night, lifting toward the light dome over the city. The
  // canvas paints everything from the horizon down, so the lower stops only
  // ever show as haze behind the skyline.
  backgroundCss:
    'linear-gradient(180deg, #040917 0%, #071230 30%, #0d2048 52%, #14365f 68%, #1c4a6d 78%, #0b1428 100%)',
  cardTint: '#f7e4c9',
  Decoration: TokyoDecoration
}
