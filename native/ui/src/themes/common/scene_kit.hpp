// Shared helpers for the effect-theme scenes (themes/a, themes/b): randomness,
// colours, CSS easing and keyframes, fixed-step simulation, a small
// canvas-2D-like painter over ImDrawList, vertex post-processing, and fonts for
// scene text. Owned by themes-a; themes-b uses it read-only (ask for additions).
//
// Porting a canvas scene:
//   ctx.save(); ctx.translate(x, y); ctx.rotate(a);      Painter p(f.dl);
//   ctx.beginPath(); ctx.ellipse(...); ctx.fill();   ->  p.save(); p.translate(x, y); p.rotate(a);
//   ctx.restore();                                       p.beginPath(); p.ellipse(...); p.fill(col); p.restore();
// Coordinates are window points; Painter(dl, origin) pre-translates by the scene
// rect's min corner so TS code using (0,0)-based clientX/innerWidth maths ports
// unchanged.
#pragma once

#include <imgui.h>

#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

#include "shiba/platform/fonts.hpp"

namespace shiba::ui::scene {

constexpr float kPi = 3.14159265358979323846f;

// ---- Randomness ---------------------------------------------------------------------

// Math.random(): uniform in [0, 1). Shared process-wide generator.
double random();
// min + Math.random() * (max - min)
inline float rnd(float min, float max) { return min + static_cast<float>(random()) * (max - min); }
// arr[Math.floor(Math.random() * arr.length)]
template <class T>
const T& pick(std::span<const T> arr) {
  return arr[static_cast<size_t>(random() * static_cast<double>(arr.size())) % arr.size()];
}

// The themes' makeRng(seed) (mulberry32), bit-exact so seeded layouts match.
struct SeededRng {
  explicit SeededRng(uint32_t seed) : s(seed) {}
  double operator()() {
    s += 0x6d2b79f5u;
    uint32_t t = s;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
  }
  float f() { return static_cast<float>((*this)()); }
  uint32_t s;
};

// ---- Colours ------------------------------------------------------------------------

// CSS rgba(r, g, b, a), a in 0..1.
inline ImU32 rgbaf(int r, int g, int b, float a = 1.0f) {
  a = a < 0 ? 0 : (a > 1 ? 1 : a);
  return IM_COL32(r, g, b, static_cast<int>(a * 255.0f + 0.5f));
}
// CSS hsl(h, s%, l%) with alpha; h in degrees, s and l in percent.
ImU32 hsl(float h, float s, float l, float a = 1.0f);
// Alpha multiplied by `a` (canvas globalAlpha).
ImU32 alphaMul(ImU32 c, float a);
// "#rrggbb" -> colour (compile-time-free helper; same as ui::hex).
ImU32 css(std::string_view hex, float alpha = 1.0f);

// ---- Easing / keyframes ----------------------------------------------------------------

// CSS cubic-bezier(x1, y1, x2, y2) evaluated at progress t (0..1).
float cubicBezier(float x1, float y1, float x2, float y2, float t);
inline float easeCss(float t) { return cubicBezier(0.25f, 0.1f, 0.25f, 1.0f, t); }  // 'ease'
inline float easeIn(float t) { return cubicBezier(0.42f, 0.0f, 1.0f, 1.0f, t); }
inline float easeOut(float t) { return cubicBezier(0.0f, 0.0f, 0.58f, 1.0f, t); }
inline float easeInOut(float t) { return cubicBezier(0.42f, 0.0f, 0.58f, 1.0f, t); }

// One property's @keyframes track: {offset 0..1, value}. CSS applies the
// animation's timing function per segment between neighbouring keyframes.
struct Key {
  float at;
  float value;
};
using EaseFn = float (*)(float);
float keyframes(std::initializer_list<Key> keys, float progress, EaseFn ease);
// Progress (0..1) of an infinite CSS animation at `time` with a (possibly
// negative) delay; before a positive delay starts it reports 0.
float loopProgress(double time, float duration, float delay = 0.0f);

// ---- Fixed-step simulation ----------------------------------------------------------------

// For TS code that advanced once per requestAnimationFrame (assumed 60 Hz):
//   int n = step.advance(f.dt); for (int i = 0; i < n; ++i) simulateOneFrame();
struct FixedStep {
  double acc = 0.0;
  float step = 1.0f / 60.0f;
  int maxSteps = 12;
  int advance(float dt);
  void reset() { acc = 0.0; }
};

// ---- Canvas-like painter ------------------------------------------------------------------

// 2D affine transform with canvas semantics: x' = a x + c y + e, y' = b x + d y + f.
struct Xform {
  float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
  ImVec2 apply(ImVec2 p) const { return ImVec2(a * p.x + c * p.y + e, b * p.x + d * p.y + f); }
  float det() const { return a * d - b * c; }
  float scale() const;  // sqrt(|det|): how much lengths grow
  void translate(float x, float y);
  void rotate(float rad);
  void scaleBy(float sx, float sy);
};

enum class LineCap { Butt, Round };

struct GradientStop2 {
  float pos;
  ImU32 color;
};

class Painter {
 public:
  explicit Painter(ImDrawList* dl, ImVec2 origin = ImVec2(0, 0));

  ImDrawList* dl;
  float globalAlpha = 1.0f;
  // Called before each shape is emitted (BakedLayer uses it to flush big
  // recordings in chunks below the 16-bit index limit).
  void (*afterEmit)(void*) = nullptr;
  void* afterEmitUser = nullptr;

  // ctx.save() / restore(): transform and globalAlpha.
  void save();
  void restore();
  void translate(float x, float y) { xf_.translate(x, y); }
  void rotate(float rad) { xf_.rotate(rad); }
  void scale(float sx, float sy) { xf_.scaleBy(sx, sy); }
  const Xform& transform() const { return xf_; }
  void setTransform(const Xform& x) { xf_ = x; }

  // ---- paths (points are transformed as they are added, like canvas) ----
  void beginPath();
  void moveTo(float x, float y);
  void lineTo(float x, float y);
  void quadraticCurveTo(float cx, float cy, float x, float y);
  void bezierCurveTo(float c1x, float c1y, float c2x, float c2y, float x, float y);
  // ctx.arc / ctx.ellipse: connects from the current point like canvas does.
  void arc(float cx, float cy, float r, float a0, float a1, bool ccw = false);
  void ellipse(float cx, float cy, float rx, float ry, float rot, float a0, float a1, bool ccw = false);
  void rect(float x, float y, float w, float h);
  void closePath();

  // Fills each subpath as its own polygon (convex fast path; `concave` uses ear
  // clipping for simple non-convex outlines). Winding is fixed up automatically.
  void fill(ImU32 col, bool concave = false);
  // Fills with a linear gradient from (x0,y0) to (x1,y1) in current-transform
  // coordinates (canvas createLinearGradient), stops' alpha included.
  void fillLinear(float x0, float y0, float x1, float y1, std::span<const GradientStop2> stops, bool concave = false);
  // Strokes each subpath. Round caps are added as half discs so translucent
  // strokes do not double up; joins are ImGui's miters.
  void stroke(ImU32 col, float width, LineCap cap = LineCap::Butt);

  // ---- shapes ----
  void fillRect(float x, float y, float w, float h, ImU32 col);
  void strokeRect(float x, float y, float w, float h, ImU32 col, float width);
  void fillCircle(float cx, float cy, float r, ImU32 col);
  void fillEllipse(float cx, float cy, float rx, float ry, float rot, ImU32 col);
  // One straight segment with an optional round cap: a single convex capsule.
  void strokeLine(float x0, float y0, float x1, float y1, ImU32 col, float width, LineCap cap = LineCap::Butt);

 private:
  struct Sub {
    std::vector<ImVec2> pts;
    bool closed = false;
  };
  void ensureSub(ImVec2 worldPt, ImVec2 localPt);
  void addWorld(ImVec2 p);
  int segmentsFor(float worldRadius, float sweep) const;
  void fillPoly(const std::vector<ImVec2>& pts, ImU32 col, bool concave);

  Xform xf_;
  std::vector<Xform> xfStack_;
  std::vector<float> alphaStack_;
  std::vector<Sub> subs_;
  ImVec2 lastLocal_{0, 0};
  ImVec2 subStartLocal_{0, 0};
  bool hasCurrent_ = false;
};

// ---- Vertex post-processing ----------------------------------------------------------

// Multiplies the alpha of every vertex added since `vtxStart` (CSS opacity on a
// group of already-drawn primitives).
void multiplyAlpha(ImDrawList* dl, int vtxStart, float alpha);
// Recolours the vertices added since `vtxStart` with a linear gradient between
// world points p0 and p1, keeping each vertex's own alpha as a coverage factor.
void shadeLinear(ImDrawList* dl, int vtxStart, ImVec2 p0, ImVec2 p1, std::span<const GradientStop2> stops);
// Applies an affine transform (about the origin) to vertices added since `vtxStart`.
void transformVertices(ImDrawList* dl, int vtxStart, const Xform& xf);
ImU32 gradientAt(std::span<const GradientStop2> stops, float t);

// ---- Soft light and sprites ----------------------------------------------------------
//
// Pre-rendered sprites packed into the font atlas, so each one is a single quad
// drawn with the same texture as every other shape (no draw-call split, nothing
// to tessellate). Prefer these to stacks of concentric translucent circles:
// they look smoother and cost a fraction of the vertices.

// A Gaussian glow (white, alpha exp(-4 r^2) fading to 0 at `radius`), tinted by
// `col` (its alpha is the peak opacity).
void glow(ImDrawList* dl, ImVec2 c, float radius, ImU32 col);
// The same glow stretched to an ellipse, rotated by `rot` radians.
void glowEllipse(ImDrawList* dl, ImVec2 c, float rx, float ry, ImU32 col, float rot = 0.0f);
// A filled, anti-aliased disc as one quad (particles: snow, stars, bubbles).
// Picks a sprite resolution so the edge stays crisp at any size; `soft` (0..1)
// widens the edge falloff for bokeh-like dots.
void dot(ImDrawList* dl, ImVec2 c, float radius, ImU32 col, float soft = 0.0f);
// A rectangle with a vertical colour ramp (atmospheric haze, fog banks, sky
// tints): `top` at y0 to `bottom` at y1.
void vband(ImDrawList* dl, float x0, float y0, float x1, float y1, ImU32 top, ImU32 bottom);
// A soft light shaft: a quad split down its centre line, `col` along the centre
// fading to transparent at both side edges and to `endFade` of `col` at the far
// end. Widths are horizontal half-widths at the top and bottom.
void lightShaft(ImDrawList* dl, ImVec2 top, float topHalf, ImVec2 bottom, float bottomHalf, ImU32 col, float endFade = 0.12f);
// Bumped whenever the sprites move in the atlas (StaticLayer re-records then).
int spriteGeneration();

// ---- Owned textures ---------------------------------------------------------------------

// A texture this module creates from CPU pixels (baked layers, the cached app
// background). Handles the ImGui 1.92 texture lifecycle: the CPU copy is
// dropped once the backend has uploaded it, and a released texture is freed
// only after the backend has destroyed it.
class OwnedTexture {
 public:
  OwnedTexture();
  ~OwnedTexture();
  OwnedTexture(const OwnedTexture&) = delete;
  OwnedTexture& operator=(const OwnedTexture&) = delete;
  // Allocates w x h RGBA8 (straight alpha) pixels; fill them, then commit().
  unsigned char* begin(int w, int h);
  void commit();
  void release();
  bool valid() const;  // committed and not destroyed by the backend
  ImTextureRef ref() const;
  int width() const { return w_; }
  int height() const { return h_; }

 private:
  ImTextureData* tex_ = nullptr;
  int w_ = 0, h_ = 0;
};
// Releases every OwnedTexture; owners see valid() == false and bake again.
void releaseOwnedTextures();
// Frees uploaded CPU copies and destroyed textures; cheap, call once a frame.
void pumpTextures();

// ---- Cached static geometry -----------------------------------------------------------

// Records shapes that only depend on the scene size (a seeded landscape) once and
// replays the vertices each frame instead of re-tessellating them; the TS
// equivalent is baking into an offscreen canvas. Rebuilt when the size or the
// atlas UVs change. Only shapes (no text or images) may be drawn in `build`.
class StaticLayer {
 public:
  template <class Build>
  void draw(ImDrawList* dl, ImVec2 origin, float width, float height, Build&& build) {
    if (!replay(dl, origin, width, height)) {
      const int vtx0 = begin(dl);
      build();
      end(dl, vtx0, origin, width, height);
    }
  }
  void invalidate() { valid_ = false; }

 private:
  bool replay(ImDrawList* dl, ImVec2 origin, float width, float height);
  int begin(ImDrawList* dl);
  void end(ImDrawList* dl, int vtx0, ImVec2 origin, float width, float height);

  std::vector<ImDrawVert> vtx_;
  std::vector<ImDrawIdx> idx_;
  float width_ = -1, height_ = -1;
  ImVec2 origin_{0, 0};
  ImVec2 uvWhite_{0, 0};
  ImVec4 uvLine_{0, 0, 0, 0};
  ImTextureID texId_ = ImTextureID_Invalid;
  void* texData_ = nullptr;
  int spriteGen_ = -1;
  int cmd0_ = 0, idx0_ = 0;
  unsigned base0_ = 0;
  bool valid_ = false;
};

// ---- Fonts for scene text -------------------------------------------------------------

// A system font face loaded for scenes (monospace HUDs, Comic Sans phrases),
// independent of the user's UI font choice. Loading happens between frames: the
// first call returns font == nullptr and schedules the load plus a redraw.
struct SceneFont {
  ImFont* font = nullptr;
  float boxScale = 1.2f;  // ImGui size per CSS px
  explicit operator bool() const { return font != nullptr; }
  float imguiSize(float cssPx) const { return cssPx * boxScale; }
  // Distance from the top of the ImGui line box to the alphabetic baseline.
  float ascent(float cssPx) const;
  float width(float cssPx, std::string_view text, float letterSpacing = 0.0f) const;
};
SceneFont sceneFont(platform::FontRole role, int cssWeight);

// Draws text with its line-box top-left at `pos` (canvas textBaseline 'top' is
// close to this). letterSpacing adds CSS letter-spacing between glyphs.
void drawText(ImDrawList* dl, const SceneFont& f, float cssPx, ImVec2 pos, ImU32 col, std::string_view text,
              float letterSpacing = 0.0f);
// canvas fillText with textBaseline 'alphabetic' and textAlign left/center/right
// (align -1, 0, 1); falls back to the UI font while the scene font loads.
void fillText(ImDrawList* dl, const SceneFont& f, float cssPx, float x, float baselineY, ImU32 col, std::string_view text,
              int align = -1);

}  // namespace shiba::ui::scene
