import { useEffect, useRef } from 'react'
import type { JSX } from 'react'
import type { DecorationProps, Gradient } from './types'
import { isBackgroundEvent } from './backgroundInput'

// A playable pixel-art platformer behind the app: the hero auto-runs forever
// across procedurally generated terrain — click (anywhere) to jump over the
// gaps and grab coins. Fall in a pit and you respawn on the next solid ground.
//
// The world is generated from deterministic per-tile hashes, so it's stable as
// it scrolls and needs no stored level. Three things give it variety: a smooth
// two-octave height field (rolling plateaus instead of one flat line), biome
// zones that repaint the tiles and swap the scenery props, and gaps that
// occasionally widen to two tiles. Behind it all sit four parallax layers —
// sun, clouds, mountains, hills — plus birds crossing the sky.
const TILE = 52
const SCROLL = 3
const GRAVITY = 0.72
const JUMP = -13.8
const HERO_FRAC = 0.28
const HERO_H = 40
// Terrain height field: LEVELS steps of STEP px above the base line.
const STEP = 32
const LEVELS = 3
// Tiles per biome zone.
const ZONE = 26

// --- jump feel ---------------------------------------------------------------
// Three standard platformer affordances, all measured in frames: you can still
// jump just after running off a ledge (coyote), a click just before landing is
// remembered and fires on touchdown (buffer), and releasing early cuts the
// climb so taps are short hops and holds are full jumps.
const COYOTE_FRAMES = 7
const BUFFER_FRAMES = 9
const RELEASE_CUT = -4.5 // vy is clamped to this when the button comes up
// Kept mild on purpose: a full-height jump clears ~155px, which comfortably
// spans a two-tile pit (104px) without the hero floating absurdly high over
// terrain whose steps are only 32px.
const RISE_GRAVITY = 0.85 // gravity multiplier while rising with the button held
const APEX_GRAVITY = 0.85 // extra float right at the top of the arc
// With nobody clicking, the hero would fall into every pit and the score would
// never leave single digits. After this long without a click he jumps for
// himself; the next click hands control straight back.
const IDLE_TAKEOVER_MS = 2500
// How close (px) the hero gets to a pit's edge before the auto-jump fires.
const AUTO_JUMP_LEAD = 26

const BEST_KEY = 'productivityhub.platformer.best'
// The sidebar is an opaque 220px column, so HUD content starts clear of it.
const HUD_LEFT = 240

type Biome = 'grass' | 'desert' | 'stone' | 'snow'

type Palette = {
  cap: string // grass/sand/snow surface strip
  capShade: string
  body: string // dirt/rock body
  bodyShade: string
  hill: string // parallax hill silhouette for this biome
}

const PALETTES: Record<Biome, Palette> = {
  grass: { cap: '#6ab04c', capShade: '#4e8c37', body: '#8d5a2b', bodyShade: '#6f4520', hill: 'rgba(90,160,90,0.38)' },
  desert: { cap: '#e6c377', capShade: '#cba659', body: '#c99a4e', bodyShade: '#a87c39', hill: 'rgba(214,180,120,0.38)' },
  stone: { cap: '#8d9099', body: '#5c6068', capShade: '#6f737c', bodyShade: '#474b52', hill: 'rgba(120,128,142,0.38)' },
  snow: { cap: '#eaf4ff', capShade: '#c8dcf0', body: '#9fb3c8', bodyShade: '#7d92a8', hill: 'rgba(180,205,230,0.42)' }
}

// Deterministic per-tile pseudo-randoms so terrain is stable as it scrolls.
//
// This is an integer avalanche hash, NOT the usual `fract(sin(i * k) * big)`
// trick: with a sin-based hash, consecutive tile indices advance the phase by a
// fixed ~1.44 rad, so neighbouring tiles come out strongly correlated and any
// `rand(i) < p` test clusters — which turned the terrain into regularly spaced
// pillars instead of occasional pits. Mixing the bits decorrelates neighbours.
function rand(i: number, salt: number): number {
  let h = Math.imul(i | 0, 374761393) + Math.imul(salt | 0, 668265263)
  h = Math.imul(h ^ (h >>> 13), 1274126177)
  h ^= h >>> 16
  return (h >>> 0) / 4294967296
}

function biomeOf(i: number): Biome {
  const r = rand(Math.floor(i / ZONE), 21)
  if (r < 0.44) return 'grass'
  if (r < 0.66) return 'desert'
  if (r < 0.85) return 'stone'
  return 'snow'
}

// Two smooth octaves quantized into steps. Because both sines are low
// frequency, the level changes by at most one step between adjacent tiles —
// so the terrain rolls instead of throwing up unjumpable walls.
function terrainLevel(i: number): number {
  const h = Math.sin(i * 0.11) * 0.6 + Math.sin(i * 0.037 + 2.1) * 0.4
  return Math.round(((h + 1) / 2) * LEVELS)
}

const GAP_CHANCE = 0.13

function gapStartsAt(i: number): boolean {
  // A gap may begin here only if none of the three previous tiles began one.
  // Three (not two) is what guarantees at least a 2-tile landing platform after
  // a widened pit — with a two-tile guard, a 2-wide pit could be followed by a
  // single 52px tile and then another pit, which is not a fair landing.
  return (
    i >= 6 &&
    rand(i, 1) < GAP_CHANCE &&
    rand(i - 1, 1) >= GAP_CHANCE &&
    rand(i - 2, 1) >= GAP_CHANCE &&
    rand(i - 3, 1) >= GAP_CHANCE
  )
}

function isGap(i: number): boolean {
  if (i < 6) return false
  if (gapStartsAt(i)) return true
  // Second tile of a widened, two-tile pit — but only when the far bank isn't
  // higher than the near one, so the longer jump always stays makeable.
  return gapStartsAt(i - 1) && rand(i - 1, 4) < 0.26 && terrainLevel(i + 1) <= terrainLevel(i - 2)
}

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

type Bird = { x: number; y: number; scale: number; speed: number; flap: number; flapRate: number }

function PlatformerDecoration(_props: DecorationProps): JSX.Element {
  const canvasRef = useRef<HTMLCanvasElement | null>(null)

  useEffect(() => {
    const canvas = canvasRef.current
    const ctx = canvas?.getContext('2d')
    if (!canvas || !ctx) return

    let width = 0
    let height = 0
    let frame = 0
    let offset = 0
    let baseY = 0
    const hero = { y: 0, vy: 0, onGround: true }
    // Rendered separately from the physics Y so stepping up onto a higher
    // plateau eases instead of teleporting.
    let renderY = 0
    const collected = new Set<number>()
    let coins = 0
    let best = readBest()
    // Distance is measured from the start of the current run, so falling in a
    // pit actually costs something and BEST is a real record to beat.
    let runStart = 0
    let birds: Bird[] = []
    let popups: { x: number; y: number; t: number }[] = []
    let fellAt = 0

    // jump input state
    let coyote = 0
    let jumpBuffer = 0
    let holding = false
    let lastClickAt = 0
    let auto = true // true while the hero is jumping for himself

    // Surface Y for a tile, or null for a gap.
    function surfaceY(i: number): number | null {
      if (isGap(i)) return null
      return baseY - terrainLevel(i) * STEP
    }

    function heroScreenX(): number {
      return Math.round(width * HERO_FRAC)
    }
    function heroTileIndex(): number {
      return Math.floor((offset + heroScreenX()) / TILE)
    }
    function meters(): number {
      return Math.max(0, Math.floor((offset - runStart) / 40))
    }
    function score(): number {
      return meters() + coins * 10
    }

    function spawnBird(offscreen: boolean): Bird {
      return {
        x: offscreen ? width + 40 + Math.random() * 200 : Math.random() * width,
        y: height * (0.08 + Math.random() * 0.26),
        scale: 5 + Math.random() * 7,
        // Birds fly against the scroll, so they cross the screen briskly.
        speed: 26 + Math.random() * 46,
        flap: Math.random() * Math.PI * 2,
        flapRate: 7 + Math.random() * 4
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
      baseY = height - 96
      hero.y = (surfaceY(heroTileIndex()) ?? baseY) - HERO_H
      hero.vy = 0
      renderY = hero.y
      birds = Array.from({ length: Math.max(3, Math.min(7, Math.round(width / 280))) }, () => spawnBird(false))
    }

    function onDown(e: MouseEvent): void {
      // Only a press on the wallpaper counts — clicking a button in the app
      // must not make the hero jump or steal him from the autopilot.
      if (!isBackgroundEvent(e)) return
      jumpBuffer = BUFFER_FRAMES
      holding = true
      lastClickAt = performance.now()
    }

    function onUp(): void {
      // Deliberately NOT gated: a release always clears `holding`, whatever it
      // happens to be over. Gating it would strand the flag on true when you
      // press the background and release over a card, leaving the hero stuck in
      // low-gravity ascent forever.
      holding = false
      // Cut the climb short so a quick tap is a small hop.
      if (hero.vy < RELEASE_CUT) hero.vy = RELEASE_CUT
    }

    // Idle play: look a couple of tiles ahead and take off just before the lip
    // of the next pit, holding for a full-height jump. Uses the same jump
    // buffer as a real click, so there's one code path for taking off.
    function autoJump(): void {
      if (!hero.onGround) return
      const worldX = offset + heroScreenX()
      const i = heroTileIndex()
      for (let k = 1; k <= 3; k++) {
        if (!isGap(i + k)) continue
        const d = (i + k) * TILE - worldX
        if (d <= AUTO_JUMP_LEAD) {
          jumpBuffer = BUFFER_FRAMES
          holding = true
        }
        return
      }
    }

    function respawn(): void {
      // Find the next solid tile ahead and drop the hero onto it.
      let i = heroTileIndex()
      let guard = 0
      while (isGap(i) && guard++ < 200) i++
      offset = i * TILE - heroScreenX()
      hero.y = (surfaceY(i) ?? baseY) - HERO_H
      hero.vy = 0
      hero.onGround = true
      renderY = hero.y
      fellAt = performance.now()
      // The run ends here: bank the score, wipe the coins, and start measuring
      // distance again from this spot.
      if (score() > best) {
        best = score()
        writeBest(best)
      }
      coins = 0
      collected.clear()
      runStart = offset
    }

    // --- background layers ---------------------------------------------------

    function drawSun(now: number): void {
      const sx = width - 110
      const sy = 96
      const pulse = 1 + Math.sin(now / 1400) * 0.03
      const glow = ctx!.createRadialGradient(sx, sy, 0, sx, sy, 130 * pulse)
      glow.addColorStop(0, 'rgba(255, 246, 200, 0.85)')
      glow.addColorStop(0.35, 'rgba(255, 232, 150, 0.35)')
      glow.addColorStop(1, 'rgba(255, 232, 150, 0)')
      ctx!.fillStyle = glow
      ctx!.beginPath()
      ctx!.arc(sx, sy, 130 * pulse, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = 'rgba(255, 250, 224, 0.95)'
      ctx!.beginPath()
      ctx!.arc(sx, sy, 32, 0, Math.PI * 2)
      ctx!.fill()
    }

    // Clouds on two parallax speeds so the sky has depth rather than one
    // sliding band.
    function drawClouds(): void {
      const bands: [number, number, number, number][] = [
        // [parallax, spacing, y base, alpha]
        [0.08, 420, 0.09, 0.42],
        [0.16, 300, 0.2, 0.7]
      ]
      for (const [par, spacing, yFrac, alpha] of bands) {
        const shift = offset * par
        const start = Math.floor(shift / spacing) - 1
        const count = Math.ceil(width / spacing) + 3
        for (let k = start; k < start + count; k++) {
          const cx = k * spacing - shift + rand(k, 41) * spacing * 0.5
          const cy = height * yFrac + rand(k, 42) * 60
          const s = 14 + rand(k, 43) * 18
          ctx!.globalAlpha = alpha
          ctx!.fillStyle = '#ffffff'
          const puffs = 3 + Math.floor(rand(k, 44) * 3)
          for (let p = 0; p < puffs; p++) {
            const px = cx + (p - (puffs - 1) / 2) * s * 1.15
            const py = cy + (p % 2 === 0 ? 0 : s * 0.3)
            ctx!.beginPath()
            ctx!.arc(px, py, s * (0.66 + rand(k * 7 + p, 45) * 0.5), 0, Math.PI * 2)
            ctx!.fill()
          }
        }
      }
      ctx!.globalAlpha = 1
    }

    // Distant snow-capped mountains — slowest moving solid layer.
    function drawMountains(): void {
      const par = 0.2
      const span = 300
      const shift = offset * par
      const start = Math.floor(shift / span) - 1
      const bottom = baseY - 12
      for (let k = start; k < start + Math.ceil(width / span) + 3; k++) {
        const x = k * span - shift
        const h = 150 + rand(k, 31) * 170
        const halfW = span * (0.62 + rand(k, 32) * 0.4)
        const apex = bottom - h
        ctx!.fillStyle = 'rgba(108, 132, 168, 0.42)'
        ctx!.beginPath()
        ctx!.moveTo(x - halfW, bottom)
        ctx!.lineTo(x, apex)
        ctx!.lineTo(x + halfW, bottom)
        ctx!.closePath()
        ctx!.fill()
        // shaded lee face
        ctx!.fillStyle = 'rgba(84, 106, 140, 0.34)'
        ctx!.beginPath()
        ctx!.moveTo(x, apex)
        ctx!.lineTo(x + halfW, bottom)
        ctx!.lineTo(x + halfW * 0.16, bottom)
        ctx!.closePath()
        ctx!.fill()
        // snow cap
        const capH = h * 0.24
        ctx!.fillStyle = 'rgba(246, 251, 255, 0.7)'
        ctx!.beginPath()
        ctx!.moveTo(x, apex)
        ctx!.lineTo(x + halfW * (capH / h), apex + capH)
        ctx!.lineTo(x - halfW * (capH / h), apex + capH)
        ctx!.closePath()
        ctx!.fill()
      }
    }

    // Rolling hills, tinted by whatever biome is currently on screen so the
    // background agrees with the ground.
    function drawHills(): void {
      const par = 0.45
      const span = 40
      const shift = offset * par
      const bottom = baseY + 18
      ctx!.fillStyle = PALETTES[biomeOf(heroTileIndex())].hill
      ctx!.beginPath()
      ctx!.moveTo(-2, bottom)
      for (let x = -2; x <= width + span; x += span) {
        const i = Math.floor((shift + x) / span)
        // Smooth octaves, not the hash — hills should roll, and a decorrelated
        // per-step random would read as a jagged city skyline.
        const h = 78 + Math.sin(i * 0.13) * 36 + Math.sin(i * 0.41 + 1.7) * 15
        ctx!.lineTo(x, bottom - h)
        ctx!.lineTo(x + span, bottom - h)
      }
      ctx!.lineTo(width + span, bottom)
      ctx!.closePath()
      ctx!.fill()
    }

    function drawBird(b: Bird): void {
      const s = b.scale
      const beat = Math.sin(b.flap)
      ctx!.save()
      ctx!.translate(b.x, b.y)
      ctx!.globalAlpha = 0.5
      ctx!.strokeStyle = '#3d4a5c'
      ctx!.lineWidth = Math.max(1.2, s * 0.19)
      ctx!.lineCap = 'round'
      ctx!.beginPath()
      ctx!.moveTo(-s, -beat * s * 0.6)
      ctx!.quadraticCurveTo(-s * 0.45, beat * s * 0.18, 0, 0)
      ctx!.quadraticCurveTo(s * 0.45, beat * s * 0.18, s, -beat * s * 0.6)
      ctx!.stroke()
      ctx!.restore()
    }

    // --- terrain props -------------------------------------------------------

    // One decorative prop per eligible tile, chosen by biome. These are pure
    // scenery — nothing here collides.
    function drawProp(biome: Biome, x: number, top: number, roll: number, i: number): void {
      const cx = x + TILE / 2
      switch (biome) {
        case 'grass':
          if (roll < 0.35) {
            // bush
            ctx!.fillStyle = '#4e8c37'
            for (const [ox, oy, r] of [
              [-9, 0, 9],
              [9, 0, 8],
              [0, -5, 11]
            ]) {
              ctx!.beginPath()
              ctx!.arc(cx + ox, top - 6 + oy, r, 0, Math.PI * 2)
              ctx!.fill()
            }
          } else if (roll < 0.7) {
            // flower
            ctx!.strokeStyle = '#4e8c37'
            ctx!.lineWidth = 2
            ctx!.beginPath()
            ctx!.moveTo(cx, top)
            ctx!.lineTo(cx, top - 14)
            ctx!.stroke()
            ctx!.fillStyle = rand(i, 61) < 0.5 ? '#f2748f' : '#f6d34a'
            for (let p = 0; p < 5; p++) {
              const a = (p / 5) * Math.PI * 2
              ctx!.beginPath()
              ctx!.arc(cx + Math.cos(a) * 4, top - 17 + Math.sin(a) * 4, 3, 0, Math.PI * 2)
              ctx!.fill()
            }
            ctx!.fillStyle = '#fff6d0'
            ctx!.beginPath()
            ctx!.arc(cx, top - 17, 2.2, 0, Math.PI * 2)
            ctx!.fill()
          } else {
            // small tree
            ctx!.fillStyle = '#6f4520'
            ctx!.fillRect(cx - 3, top - 22, 6, 22)
            ctx!.fillStyle = '#3f8c46'
            ctx!.beginPath()
            ctx!.arc(cx, top - 32, 15, 0, Math.PI * 2)
            ctx!.fill()
            ctx!.fillStyle = '#4fa356'
            ctx!.beginPath()
            ctx!.arc(cx - 6, top - 36, 10, 0, Math.PI * 2)
            ctx!.fill()
          }
          break
        case 'desert':
          if (roll < 0.45) {
            // cactus with one arm
            ctx!.fillStyle = '#3f8f5c'
            ctx!.fillRect(cx - 5, top - 40, 10, 40)
            ctx!.fillRect(cx + 5, top - 30, 9, 7)
            ctx!.fillRect(cx + 11, top - 38, 7, 15)
            ctx!.fillStyle = 'rgba(255,255,255,0.16)'
            ctx!.fillRect(cx - 5, top - 40, 3, 40)
          } else if (roll < 0.78) {
            // Sun-bleached rock. The dome is centred ON the surface line, not
            // above it — an `ellipse(..., PI, 2*PI)` draws only the upper half,
            // so its flat edge lands at the centre Y. Centring it above the
            // ground left the rock hovering.
            ctx!.fillStyle = '#a87c39'
            ctx!.beginPath()
            ctx!.ellipse(cx, top, 14, 9, 0, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
            ctx!.fillStyle = '#c99a4e'
            ctx!.beginPath()
            ctx!.ellipse(cx - 3, top, 7, 5, 0, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
          } else {
            // dry shrub
            ctx!.strokeStyle = '#9a7b42'
            ctx!.lineWidth = 2
            for (let k = -2; k <= 2; k++) {
              ctx!.beginPath()
              ctx!.moveTo(cx, top)
              ctx!.lineTo(cx + k * 6, top - 14 - Math.abs(k) * -2)
              ctx!.stroke()
            }
          }
          break
        case 'stone':
          if (roll < 0.4) {
            // Boulder, resting on the surface line rather than floating above it.
            ctx!.fillStyle = '#6f737c'
            ctx!.beginPath()
            ctx!.arc(cx, top, 13, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
            ctx!.fillStyle = '#878b95'
            ctx!.beginPath()
            ctx!.arc(cx - 4, top, 6, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
          } else if (roll < 0.74) {
            // crystal spire
            ctx!.fillStyle = 'rgba(140, 200, 240, 0.75)'
            ctx!.beginPath()
            ctx!.moveTo(cx, top - 30)
            ctx!.lineTo(cx + 8, top)
            ctx!.lineTo(cx - 8, top)
            ctx!.closePath()
            ctx!.fill()
            ctx!.fillStyle = 'rgba(220, 245, 255, 0.6)'
            ctx!.beginPath()
            ctx!.moveTo(cx, top - 30)
            ctx!.lineTo(cx, top)
            ctx!.lineTo(cx - 8, top)
            ctx!.closePath()
            ctx!.fill()
          } else {
            // mushroom
            ctx!.fillStyle = '#e8e2d4'
            ctx!.fillRect(cx - 3, top - 13, 6, 13)
            ctx!.fillStyle = '#c8524a'
            ctx!.beginPath()
            ctx!.arc(cx, top - 13, 10, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
          }
          break
        case 'snow':
          if (roll < 0.5) {
            // snow-laden pine
            ctx!.fillStyle = '#5a4630'
            ctx!.fillRect(cx - 3, top - 12, 6, 12)
            for (let t = 0; t < 3; t++) {
              const ty = top - 14 - t * 11
              const hw = 15 - t * 4
              ctx!.fillStyle = '#2f6b48'
              ctx!.beginPath()
              ctx!.moveTo(cx, ty - 15)
              ctx!.lineTo(cx + hw, ty)
              ctx!.lineTo(cx - hw, ty)
              ctx!.closePath()
              ctx!.fill()
              ctx!.fillStyle = 'rgba(240, 250, 255, 0.75)'
              ctx!.beginPath()
              ctx!.moveTo(cx, ty - 15)
              ctx!.lineTo(cx - hw, ty)
              ctx!.lineTo(cx - hw * 0.35, ty)
              ctx!.closePath()
              ctx!.fill()
            }
          } else if (roll < 0.8) {
            // snow mound, sitting on the surface line
            ctx!.fillStyle = 'rgba(240, 250, 255, 0.9)'
            ctx!.beginPath()
            ctx!.ellipse(cx, top, 17, 11, 0, Math.PI, Math.PI * 2)
            ctx!.closePath()
            ctx!.fill()
          } else {
            // ice shards
            ctx!.fillStyle = 'rgba(180, 225, 245, 0.8)'
            for (const [ox, h] of [
              [-7, 16],
              [2, 24],
              [9, 13]
            ]) {
              ctx!.beginPath()
              ctx!.moveTo(cx + ox, top - h)
              ctx!.lineTo(cx + ox + 4, top)
              ctx!.lineTo(cx + ox - 4, top)
              ctx!.closePath()
              ctx!.fill()
            }
          }
          break
      }
    }

    function drawCoin(cx: number, cy: number): void {
      ctx!.fillStyle = '#ffd54a'
      ctx!.beginPath()
      ctx!.arc(cx, cy, 9, 0, Math.PI * 2)
      ctx!.fill()
      ctx!.fillStyle = '#e0a92e'
      ctx!.fillRect(cx - 2, cy - 5, 4, 10)
    }

    function drawHud(now: number): void {
      const boxW = 268
      const boxH = 52
      const x = HUD_LEFT
      const y = 18
      ctx!.fillStyle = 'rgba(12, 32, 48, 0.28)'
      ctx!.beginPath()
      ctx!.roundRect(x, y, boxW, boxH, 10)
      ctx!.fill()
      ctx!.strokeStyle = 'rgba(255,255,255,0.25)'
      ctx!.lineWidth = 1
      ctx!.stroke()

      ctx!.textBaseline = 'middle'
      ctx!.textAlign = 'left'
      ctx!.font = 'bold 11px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255,255,255,0.6)'
      ctx!.fillText('SCORE', x + 14, y + 16)
      ctx!.fillText('COINS', x + 108, y + 16)
      ctx!.fillText('BEST', x + 194, y + 16)

      ctx!.font = 'bold 19px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255,255,255,0.95)'
      ctx!.fillText(String(Math.min(9999, score())).padStart(4, '0'), x + 14, y + 34)
      ctx!.fillText(`${coins}`, x + 122, y + 34)
      ctx!.fillStyle = 'rgba(255,255,255,0.7)'
      ctx!.fillText(String(best).padStart(4, '0'), x + 194, y + 34)
      // little coin glyph next to the coin count
      ctx!.fillStyle = '#ffd54a'
      ctx!.beginPath()
      ctx!.arc(x + 112, y + 34, 6, 0, Math.PI * 2)
      ctx!.fill()

      // Biome label, so a zone change reads as going somewhere new.
      ctx!.textAlign = 'left'
      ctx!.font = 'bold 11px ui-monospace, "SF Mono", monospace'
      ctx!.fillStyle = 'rgba(255,255,255,0.5)'
      ctx!.fillText(
        `${biomeOf(heroTileIndex()).toUpperCase()}  ·  ${meters()}m  ·  ${auto ? 'AUTO — click to jump' : 'YOU'}`,
        x + 14,
        y + boxH + 14
      )

      if (fellAt && now - fellAt < 700) {
        ctx!.textAlign = 'center'
        ctx!.font = 'bold 16px ui-monospace, "SF Mono", monospace'
        ctx!.fillStyle = `rgba(255, 170, 170, ${0.9 * (1 - (now - fellAt) / 700)})`
        ctx!.fillText('OOF', heroScreenX(), baseY - 150)
      }
    }

    function tick(now: number): void {
      offset += SCROLL
      ctx!.clearRect(0, 0, width, height)

      // --- background, far to near ---
      drawSun(now)
      drawClouds()
      drawMountains()
      drawHills()

      for (const b of birds) {
        b.x -= (b.speed + SCROLL * 12) * (1 / 60)
        b.flap += b.flapRate / 60
        b.y += Math.sin(now / 900 + b.x * 0.01) * 0.2
        if (b.x < -40) Object.assign(b, spawnBird(true))
        drawBird(b)
      }

      // --- terrain ---
      const startTile = Math.floor(offset / TILE) - 1
      const endTile = Math.ceil((offset + width) / TILE) + 1
      const hx = heroScreenX()
      for (let i = startTile; i <= endTile; i++) {
        const top = surfaceY(i)
        if (top === null) continue
        const x = i * TILE - offset
        const pal = PALETTES[biomeOf(i)]

        // surface strip + body (pixel look)
        ctx!.fillStyle = pal.cap
        ctx!.fillRect(x, top, TILE, 12)
        ctx!.fillStyle = pal.capShade
        ctx!.fillRect(x, top + 10, TILE, 3)
        ctx!.fillStyle = pal.body
        ctx!.fillRect(x, top + 12, TILE, height - top - 12)
        // a seam on the left edge of each tile reads as blocky masonry
        ctx!.fillStyle = 'rgba(0,0,0,0.08)'
        ctx!.fillRect(x, top + 12, 3, height - top - 12)
        // speckles so large dirt faces aren't flat
        ctx!.fillStyle = pal.bodyShade
        for (let s = 0; s < 3; s++) {
          const sx = x + 8 + rand(i * 3 + s, 51) * (TILE - 20)
          const sy = top + 22 + rand(i * 3 + s, 52) * 60
          if (sy < height) ctx!.fillRect(sx, sy, 5, 4)
        }
        // A vertical wall where this tile steps up above its left neighbour.
        const leftTop = surfaceY(i - 1)
        if (leftTop !== null && leftTop > top) {
          ctx!.fillStyle = pal.bodyShade
          ctx!.fillRect(x, top + 12, 6, leftTop - top)
        }

        // decorative prop (skipped where a coin sits, so they never overlap)
        const hasCoin = rand(i, 3) < 0.14
        if (!hasCoin && rand(i, 6) < 0.4) drawProp(biomeOf(i), x, top, rand(i, 5), i)

        // coin
        if (hasCoin && !collected.has(i)) {
          const coinX = x + TILE / 2
          const coinY = top - 42 + Math.sin(now / 200 + i) * 3
          drawCoin(coinX, coinY)
          if (Math.abs(coinX - hx) < 22 && Math.abs(coinY - renderY) < 34) {
            collected.add(i)
            coins += 1
            popups.push({ x: coinX, y: coinY, t: now })
          }
        }
      }

      // A coin hovering over every pit, as a reward for actually jumping it.
      for (let i = startTile; i <= endTile; i++) {
        if (!isGap(i) || collected.has(i)) continue
        const coinX = i * TILE - offset + TILE / 2
        const coinY = baseY - 96 + Math.sin(now / 220 + i) * 4
        drawCoin(coinX, coinY)
        if (Math.abs(coinX - hx) < 24 && Math.abs(coinY - renderY) < 38) {
          collected.add(i)
          coins += 1
          popups.push({ x: coinX, y: coinY, t: now })
        }
      }

      // Keep the collected set from growing without bound over a long session.
      if (collected.size > 500) {
        for (const i of collected) if (i < startTile - 40) collected.delete(i)
      }

      // --- jump input: coyote time + buffered press ---
      auto = now - lastClickAt > IDLE_TAKEOVER_MS
      if (auto) autoJump()
      if (jumpBuffer > 0) jumpBuffer -= 1
      if (hero.onGround) coyote = COYOTE_FRAMES
      else if (coyote > 0) coyote -= 1
      if (jumpBuffer > 0 && coyote > 0) {
        hero.vy = JUMP
        hero.onGround = false
        coyote = 0
        jumpBuffer = 0
      }

      // --- hero physics ---
      // Lighter gravity while rising with the button held, plus a touch of
      // float at the apex — the two tweaks that make a jump feel controlled
      // rather than yanked back down.
      let g = GRAVITY
      if (hero.vy < 0 && holding) g *= RISE_GRAVITY
      if (Math.abs(hero.vy) < 2.4) g *= APEX_GRAVITY
      hero.vy += g
      hero.y += hero.vy
      const under = surfaceY(heroTileIndex())
      if (under !== null && hero.y + HERO_H >= under && hero.vy >= 0) {
        hero.y = under - HERO_H
        hero.vy = 0
        hero.onGround = true
      } else {
        hero.onGround = false
      }
      if (hero.y > height + 80) respawn()

      // Ease the drawn position so stepping up a plateau looks like a stride
      // rather than a teleport; airborne frames track physics exactly.
      if (hero.onGround) renderY += (hero.y - renderY) * 0.45
      else renderY = hero.y

      // --- hero (pixel character) ---
      const hy = renderY
      const run = Math.floor(now / 110) % 2 === 0
      // contact shadow
      const shadowTop = surfaceY(heroTileIndex())
      if (shadowTop !== null) {
        const lift = Math.max(0, shadowTop - HERO_H - hy)
        ctx!.globalAlpha = Math.max(0.08, 0.28 - lift / 400)
        ctx!.fillStyle = '#000'
        ctx!.beginPath()
        ctx!.ellipse(hx, shadowTop + 2, 14 - lift / 30, 4, 0, 0, Math.PI * 2)
        ctx!.fill()
        ctx!.globalAlpha = 1
      }
      ctx!.fillStyle = '#e94f4f' // hat/cap
      ctx!.fillRect(hx - 10, hy, 20, 8)
      ctx!.fillStyle = '#ffd9b0' // face
      ctx!.fillRect(hx - 8, hy + 8, 16, 12)
      ctx!.fillStyle = '#2f6fed' // body
      ctx!.fillRect(hx - 9, hy + 20, 18, 16)
      ctx!.fillStyle = '#1b3f8f' // legs (2-frame run, tucked in the air)
      if (!hero.onGround) {
        ctx!.fillRect(hx - 9, hy + 36, 8, 7)
        ctx!.fillRect(hx + 2, hy + 34, 7, 7)
      } else if (run) {
        ctx!.fillRect(hx - 9, hy + 36, 8, 10)
        ctx!.fillRect(hx + 3, hy + 36, 6, 6)
      } else {
        ctx!.fillRect(hx - 9, hy + 36, 7, 8)
        ctx!.fillRect(hx + 2, hy + 36, 7, 8)
      }

      // coin pickup popups
      ctx!.textAlign = 'center'
      ctx!.textBaseline = 'middle'
      ctx!.font = 'bold 13px ui-monospace, "SF Mono", monospace'
      for (const p of popups) {
        const age = (now - p.t) / 700
        if (age > 1) continue
        ctx!.globalAlpha = 1 - age
        ctx!.fillStyle = '#ffe9a8'
        ctx!.fillText('+10', p.x, p.y - 14 - age * 24)
      }
      ctx!.globalAlpha = 1
      popups = popups.filter((p) => now - p.t < 700)

      if (score() > best) {
        best = score()
        writeBest(best)
      }
      drawHud(now)

      frame = requestAnimationFrame(tick)
    }

    build()
    window.addEventListener('resize', build)
    window.addEventListener('mousedown', onDown)
    window.addEventListener('mouseup', onUp)
    frame = requestAnimationFrame(tick)
    return () => {
      cancelAnimationFrame(frame)
      window.removeEventListener('resize', build)
      window.removeEventListener('mousedown', onDown)
      window.removeEventListener('mouseup', onUp)
    }
  }, [])

  return (
    <div className="decoration-overlay" aria-hidden="true">
      <canvas ref={canvasRef} className="decoration-overlay__canvas" />
    </div>
  )
}

export const platformer: Gradient = {
  id: 'platformer',
  name: 'Pixel Quest 🎮',
  stops: ['#7ec0ff', '#c8f0a0'],
  contrast: '#123',
  kind: 'effect',
  decoration: 'platformer',
  unlockedBy: 'games-100h',
  backgroundCss: 'linear-gradient(180deg, #7ec0ff 0%, #a9dcff 60%, #d7f3b0 100%)',
  cardTint: '#eaf6ff',
  Decoration: PlatformerDecoration
}
