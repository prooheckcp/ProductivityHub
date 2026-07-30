// Small painted "postcards" of each animated theme, drawn on a canvas in the
// Settings swatch so you can see what a theme looks like instead of a flat
// gradient. Each painter draws a representative STILL of the theme's scene into
// an arbitrary w×h box (logical pixels; the component handles DPI). Emoji are
// used only as small actors over real painted backgrounds. Color themes have no
// painter and fall back to their gradient swatch.
type Ctx = CanvasRenderingContext2D
type Painter = (ctx: Ctx, w: number, h: number) => void

function band(ctx: Ctx, w: number, y0: number, y1: number, c0: string, c1: string): void {
  const g = ctx.createLinearGradient(0, y0, 0, y1)
  g.addColorStop(0, c0)
  g.addColorStop(1, c1)
  ctx.fillStyle = g
  ctx.fillRect(0, y0, w, y1 - y0)
}

function fill(ctx: Ctx, w: number, h: number, c0: string, c1: string): void {
  band(ctx, w, 0, h, c0, c1)
}

function glyph(ctx: Ctx, ch: string, x: number, y: number, size: number): void {
  ctx.font = `${size}px sans-serif`
  ctx.textAlign = 'center'
  ctx.textBaseline = 'middle'
  ctx.fillText(ch, x, y)
}

// deterministic-ish scatter (drawn once, so Math.random is fine here)
function dots(ctx: Ctx, n: number, w: number, h: number, r: number, color: string): void {
  ctx.fillStyle = color
  for (let i = 0; i < n; i++) {
    ctx.beginPath()
    ctx.arc(Math.random() * w, Math.random() * h, Math.random() * r + 0.4, 0, Math.PI * 2)
    ctx.fill()
  }
}

const summer: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h * 0.45, '#8fd4f5', '#eafaff')
  band(ctx, w, h * 0.45, h * 0.78, '#67cdf0', '#0a6ba6')
  band(ctx, w, h * 0.78, h, '#e6c983', '#f7e2a6')
  ctx.fillStyle = '#fff4c2'
  ctx.beginPath()
  ctx.arc(w * 0.78, h * 0.24, h * 0.12, 0, Math.PI * 2)
  ctx.fill()
  // beach ball
  const bx = w * 0.3
  const by = h * 0.66
  const br = h * 0.12
  const cols = ['#ff5a5f', '#ffd23f', '#3ea7ff', '#37d67a', '#ff8f3f', '#a66bff']
  for (let i = 0; i < cols.length; i++) {
    ctx.beginPath()
    ctx.moveTo(bx, by)
    ctx.arc(bx, by, br, (i / cols.length) * Math.PI * 2, ((i + 1) / cols.length) * Math.PI * 2)
    ctx.closePath()
    ctx.fillStyle = cols[i]
    ctx.fill()
  }
}

const spaceinvaders: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#10123a', '#05010f')
  dots(ctx, 26, w, h, 1.1, 'rgba(255,255,255,0.7)')
  const size = h * 0.22
  for (let i = 0; i < 4; i++) glyph(ctx, '👾', w * (0.22 + i * 0.19), h * 0.4, size)
  // cannon
  ctx.fillStyle = '#5eead4'
  ctx.beginPath()
  ctx.moveTo(w * 0.5, h * 0.72)
  ctx.lineTo(w * 0.44, h * 0.86)
  ctx.lineTo(w * 0.56, h * 0.86)
  ctx.closePath()
  ctx.fill()
  ctx.fillStyle = '#8affc1'
  ctx.fillRect(w * 0.5 - 1.5, h * 0.58, 3, h * 0.12)
}

const flappybird: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h * 0.85, '#4ec0ca', '#7ad0d6')
  ctx.fillStyle = '#5bbf3a'
  const pw = w * 0.16
  ctx.fillRect(w * 0.62, 0, pw, h * 0.34)
  ctx.fillRect(w * 0.62 - 3, h * 0.3, pw + 6, h * 0.06)
  ctx.fillRect(w * 0.62, h * 0.6, pw, h * 0.25)
  ctx.fillRect(w * 0.62 - 3, h * 0.6, pw + 6, h * 0.06)
  ctx.fillStyle = '#ded894'
  ctx.fillRect(0, h * 0.85, w, h * 0.15)
  ctx.fillStyle = '#77c043'
  ctx.fillRect(0, h * 0.85, w, 4)
  // A drawn bird, matching the scene itself — the theme no longer uses the 🐤
  // glyph, and a swatch showing one wouldn't represent it.
  const bx = w * 0.34
  const by = h * 0.5
  const r = h * 0.13
  ctx.fillStyle = '#e8a72c'
  ctx.beginPath()
  ctx.moveTo(bx - r * 0.6, by)
  ctx.lineTo(bx - r * 1.5, by - r * 0.5)
  ctx.lineTo(bx - r * 1.45, by + r * 0.35)
  ctx.closePath()
  ctx.fill()
  ctx.fillStyle = '#ffd23f'
  ctx.beginPath()
  ctx.ellipse(bx, by, r * 1.12, r, 0, 0, Math.PI * 2)
  ctx.fill()
  ctx.fillStyle = '#f0a92b'
  ctx.beginPath()
  ctx.ellipse(bx - r * 0.4, by + r * 0.1, r * 0.6, r * 0.36, 0, 0, Math.PI * 2)
  ctx.fill()
  ctx.fillStyle = '#ffffff'
  ctx.beginPath()
  ctx.arc(bx + r * 0.5, by - r * 0.3, r * 0.33, 0, Math.PI * 2)
  ctx.fill()
  ctx.fillStyle = '#20242b'
  ctx.beginPath()
  ctx.arc(bx + r * 0.62, by - r * 0.3, r * 0.15, 0, Math.PI * 2)
  ctx.fill()
  ctx.fillStyle = '#f4762a'
  ctx.beginPath()
  ctx.moveTo(bx + r * 0.86, by - r * 0.06)
  ctx.lineTo(bx + r * 1.6, by + r * 0.12)
  ctx.lineTo(bx + r * 0.86, by + r * 0.34)
  ctx.closePath()
  ctx.fill()
}

const pacman: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#171f57', '#05010f')
  ctx.fillStyle = '#ffd98a'
  for (let x = w * 0.12; x < w; x += w * 0.13) {
    ctx.beginPath()
    ctx.arc(x, h * 0.5, 2, 0, Math.PI * 2)
    ctx.fill()
  }
  // pac
  ctx.fillStyle = '#ffe11a'
  ctx.beginPath()
  ctx.moveTo(w * 0.3, h * 0.5)
  ctx.arc(w * 0.3, h * 0.5, h * 0.16, 0.35, Math.PI * 2 - 0.35)
  ctx.closePath()
  ctx.fill()
  // ghost
  const gx = w * 0.68
  const gy = h * 0.5
  const r = h * 0.15
  ctx.fillStyle = '#ff5252'
  ctx.beginPath()
  ctx.arc(gx, gy, r, Math.PI, 0)
  ctx.lineTo(gx + r, gy + r)
  ctx.lineTo(gx - r, gy + r)
  ctx.closePath()
  ctx.fill()
  ctx.fillStyle = '#fff'
  ctx.beginPath()
  ctx.arc(gx - r * 0.35, gy - r * 0.1, r * 0.3, 0, Math.PI * 2)
  ctx.arc(gx + r * 0.35, gy - r * 0.1, r * 0.3, 0, Math.PI * 2)
  ctx.fill()
}

const platformer: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h, '#7ec0ff', '#d7f3b0')
  // cloud
  ctx.fillStyle = 'rgba(255,255,255,0.85)'
  ctx.beginPath()
  ctx.arc(w * 0.72, h * 0.24, h * 0.07, 0, Math.PI * 2)
  ctx.arc(w * 0.8, h * 0.26, h * 0.05, 0, Math.PI * 2)
  ctx.fill()
  // ground blocks with a gap
  const gy = h * 0.72
  ctx.fillStyle = '#6ab04c'
  ctx.fillRect(0, gy, w * 0.45, 8)
  ctx.fillRect(w * 0.62, gy, w * 0.38, 8)
  ctx.fillStyle = '#8d5a2b'
  ctx.fillRect(0, gy + 8, w * 0.45, h - gy)
  ctx.fillRect(w * 0.62, gy + 8, w * 0.38, h - gy)
  // coin
  ctx.fillStyle = '#ffd54a'
  ctx.beginPath()
  ctx.arc(w * 0.72, gy - h * 0.16, h * 0.06, 0, Math.PI * 2)
  ctx.fill()
  // pixel hero
  const hx = w * 0.24
  const hy = gy - h * 0.26
  ctx.fillStyle = '#e94f4f'
  ctx.fillRect(hx - 7, hy, 14, 5)
  ctx.fillStyle = '#ffd9b0'
  ctx.fillRect(hx - 6, hy + 5, 12, 8)
  ctx.fillStyle = '#2f6fed'
  ctx.fillRect(hx - 6, hy + 13, 12, h * 0.13)
}

const underwater: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#0a4d78', '#021a2e')
  // seaweed
  ctx.strokeStyle = '#1c7a4a'
  ctx.lineWidth = 3
  for (const bx of [w * 0.15, w * 0.85]) {
    ctx.beginPath()
    ctx.moveTo(bx, h)
    for (let y = h; y > h * 0.5; y -= 8) ctx.lineTo(bx + Math.sin(y) * 5, y)
    ctx.stroke()
  }
  dots(ctx, 14, w, h, 2, 'rgba(200,240,255,0.5)')
  glyph(ctx, '🐠', w * 0.45, h * 0.45, h * 0.24)
}

const aquarium: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#1a86c4', '#0a4a78')
  ctx.fillStyle = '#e6c983'
  ctx.fillRect(0, h * 0.86, w, h * 0.14)
  dots(ctx, 12, w, h * 0.8, 1.8, 'rgba(220,245,255,0.55)')
  glyph(ctx, '🐠', w * 0.3, h * 0.4, h * 0.2)
  glyph(ctx, '🐟', w * 0.66, h * 0.58, h * 0.18)
}

const forest: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h, '#bfe6c0', '#3d7a4a')
  ctx.fillStyle = '#2f6b3c'
  const treeY = h * 0.9
  for (const tx of [w * 0.22, w * 0.5, w * 0.78]) {
    const tw = w * 0.16
    const th = h * 0.6
    ctx.beginPath()
    ctx.moveTo(tx, treeY - th)
    ctx.lineTo(tx - tw / 2, treeY)
    ctx.lineTo(tx + tw / 2, treeY)
    ctx.closePath()
    ctx.fill()
  }
  ctx.fillStyle = 'rgba(20,60,30,0.4)'
  ctx.fillRect(0, treeY, w, h - treeY)
}

const sakura: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h, '#ffd9ec', '#ffeef6')
  // branch
  ctx.strokeStyle = '#7a4a3a'
  ctx.lineWidth = 3
  ctx.beginPath()
  ctx.moveTo(0, h * 0.2)
  ctx.quadraticCurveTo(w * 0.4, h * 0.1, w, h * 0.28)
  ctx.stroke()
  for (let i = 0; i < 10; i++) glyph(ctx, '🌸', Math.random() * w, Math.random() * h, h * 0.12)
}

const snow: Painter = (ctx, w, h) => {
  band(ctx, w, 0, h, '#cfe4ff', '#eef6ff')
  ctx.fillStyle = '#fff'
  ctx.fillRect(0, h * 0.82, w, h * 0.18)
  dots(ctx, 30, w, h * 0.85, 2, 'rgba(255,255,255,0.95)')
  glyph(ctx, '❄️', w * 0.5, h * 0.4, h * 0.3)
}

const blizzard: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#8aa3bf', '#4a5f7a')
  ctx.strokeStyle = 'rgba(255,255,255,0.75)'
  ctx.lineWidth = 1.4
  for (let i = 0; i < 30; i++) {
    const x = Math.random() * w
    const y = Math.random() * h
    ctx.beginPath()
    ctx.moveTo(x, y)
    ctx.lineTo(x - 6, y + 10)
    ctx.stroke()
  }
}

const hacker: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#020a02', '#000')
  ctx.font = `${Math.round(h * 0.16)}px monospace`
  ctx.textAlign = 'center'
  ctx.textBaseline = 'middle'
  const chars = '01ｱｲｳｴｵ<>#$'
  for (let col = 0; col < 8; col++) {
    const x = (col + 0.5) * (w / 8)
    for (let row = 0; row < 5; row++) {
      const y = (row + 0.5) * (h / 5)
      ctx.fillStyle = `rgba(80,255,120,${0.25 + Math.random() * 0.7})`
      ctx.fillText(chars[Math.floor(Math.random() * chars.length)], x, y)
    }
  }
}

const antigravity: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#150f36', '#4c1d95')
  const gap = Math.max(10, h / 6)
  for (let y = gap / 2; y < h; y += gap) {
    for (let x = gap / 2; x < w; x += gap) {
      const hue = ((x / w + y / h) * 300) % 360
      ctx.fillStyle = `hsl(${hue}, 85%, 65%)`
      ctx.beginPath()
      ctx.arc(x, y, 2.2, 0, Math.PI * 2)
      ctx.fill()
    }
  }
}

const doge: Painter = (ctx, w, h) => {
  fill(ctx, w, h, '#ffe9a8', '#ffc94d')
  glyph(ctx, '🐕', w * 0.62, h * 0.56, h * 0.5)
  ctx.fillStyle = '#e05aa0'
  ctx.font = `italic bold ${Math.round(h * 0.14)}px "Comic Sans MS", cursive`
  ctx.textAlign = 'left'
  ctx.textBaseline = 'middle'
  ctx.fillText('wow', w * 0.08, h * 0.3)
  ctx.fillStyle = '#57b04a'
  ctx.fillText('such theme', w * 0.06, h * 0.72)
}

// The avenue shot in miniature: one-point perspective down the street, tower
// centred on the vanishing point, buildings closing in from both kerbs, light
// trails converging. Same composition as the live scene, held still.
const tokyo: Painter = (ctx, w, h) => {
  const vpX = w * 0.5
  const vpY = h * 0.58

  band(ctx, w, 0, vpY, '#040917', '#14365f')
  dots(ctx, 14, w, h * 0.35, 0.6, 'rgba(223, 232, 255, 0.45)')

  // Tokyo Tower: flared base, main deck, mast.
  const th = h * 0.62
  const base = vpY + h * 0.02
  const halfAt = (t: number): number => w * 0.09 * Math.pow(1 - t / 0.75, 1.5)
  ctx.strokeStyle = '#ffb03a'
  ctx.lineWidth = 1
  for (const side of [-1, 1]) {
    ctx.beginPath()
    for (let i = 0; i <= 24; i++) {
      const t = (i / 24) * 0.86
      const px = vpX + side * (t >= 0.62 ? w * 0.012 : halfAt(t))
      const py = base - th * t
      if (i === 0) ctx.moveTo(px, py)
      else ctx.lineTo(px, py)
    }
    ctx.stroke()
  }
  ctx.beginPath()
  ctx.moveTo(vpX, base - th * 0.86)
  ctx.lineTo(vpX, base - th)
  ctx.stroke()
  ctx.fillStyle = '#ff9a2e'
  ctx.fillRect(vpX - w * 0.045, base - th * 0.52, w * 0.09, h * 0.016)

  // Buildings marching toward the vanishing point on both sides.
  ctx.fillStyle = '#0d1a35'
  for (let i = 0; i < 5; i++) {
    const p = 1 - i * 0.18
    const bw = w * 0.13 * p
    const bh = h * (0.34 - i * 0.05)
    ctx.fillRect(vpX - w * 0.5 * p - bw * 0.2, vpY - bh, bw, bh + h * 0.2)
    ctx.fillRect(vpX + w * 0.5 * p - bw * 0.8, vpY - bh, bw, bh + h * 0.2)
  }
  dots(ctx, 30, w, vpY, 0.5, 'rgba(214, 232, 255, 0.7)')

  // Road, converging on the vanishing point.
  ctx.fillStyle = '#0c1226'
  ctx.beginPath()
  ctx.moveTo(vpX - w * 0.02, vpY)
  ctx.lineTo(vpX + w * 0.02, vpY)
  ctx.lineTo(w * 1.05, h)
  ctx.lineTo(-w * 0.05, h)
  ctx.closePath()
  ctx.fill()

  // Light trails sweeping up the street.
  ctx.lineCap = 'round'
  ctx.strokeStyle = 'rgba(255, 246, 224, 0.9)'
  ctx.lineWidth = 2
  ctx.beginPath()
  ctx.moveTo(w * 0.72, h)
  ctx.lineTo(vpX + w * 0.03, vpY + h * 0.03)
  ctx.stroke()
  ctx.strokeStyle = 'rgba(255, 90, 70, 0.85)'
  ctx.beginPath()
  ctx.moveTo(w * 0.2, h)
  ctx.lineTo(vpX - w * 0.03, vpY + h * 0.03)
  ctx.stroke()

  // Lamp glow either side.
  ctx.fillStyle = 'rgba(255, 196, 110, 0.85)'
  ctx.beginPath()
  ctx.arc(w * 0.13, vpY - h * 0.1, h * 0.025, 0, Math.PI * 2)
  ctx.arc(w * 0.87, vpY - h * 0.06, h * 0.02, 0, Math.PI * 2)
  ctx.fill()
}

export const THEME_PREVIEWS: Record<string, Painter> = {
  tokyo,
  summer,
  spaceinvaders,
  flappybird,
  pacman,
  platformer,
  underwater,
  aquarium,
  forest,
  sakura,
  snow,
  blizzard,
  hacker,
  antigravity,
  doge
}
