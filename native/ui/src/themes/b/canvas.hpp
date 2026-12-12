// A small CanvasRenderingContext2D stand-in on top of ImDrawList, so the scene
// code in theme/themes/*.tsx can be ported nearly line for line: a transform
// stack, globalAlpha, paths (lines, quadratic/cubic Béziers, arcs, ellipses),
// solid and gradient fills, strokes with round caps, radial glows and text.
//
// Private to themes-b (namespace themes_b) so it cannot clash with themes-a's
// shared helpers in themes/common/.
#pragma once

#include <imgui.h>

#include <initializer_list>
#include <string_view>
#include <vector>

#include "themes/common/scene_kit.hpp"

namespace shiba::ui::themes_b {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTau = 6.28318530717959f;

// 2D affine matrix in canvas order: x' = a*x + c*y + e, y' = b*x + d*y + f.
struct Mat2D {
  float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
  ImVec2 apply(float x, float y) const { return ImVec2(a * x + c * y + e, b * x + d * y + f); }
  ImVec2 apply(ImVec2 p) const { return apply(p.x, p.y); }
  // this * m (canvas ctx.transform semantics: m applies first)
  Mat2D mul(const Mat2D& m) const {
    return Mat2D{a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d,
                 a * m.e + c * m.f + e, b * m.e + d * m.f + f};
  }
  float scale() const;  // sqrt(|det|): how much lengths grow
};

struct Stop {
  float t;
  ImU32 col;
};

// rgba() with a float alpha, as CSS writes it.
constexpr ImU32 rgbaf(int r, int g, int b, float a) {
  return IM_COL32(r, g, b, static_cast<int>(a * 255.0f + 0.5f));
}
ImU32 lerpColor(ImU32 a, ImU32 b, float t);
ImU32 mulAlpha(ImU32 c, float alpha);
// Colour of a multi-stop gradient at t (clamped like canvas).
ImU32 sampleStops(const Stop* stops, int n, float t);

enum class Baseline { Alphabetic, Middle, Top };

class Layer;

class Canvas {
 public:
  // Starts a frame: draws into `dl` with canvas (0,0) at `origin`.
  void begin(ImDrawList* dl, ImVec2 origin);
  ImDrawList* drawList() const { return dl_; }

  // ---- state ----
  void save();
  void restore();
  void translate(float x, float y);
  void rotate(float radians);
  void scale(float sx, float sy);
  void transform(float a, float b, float c, float d, float e, float f);
  void resetTransform();  // back to the frame's origin
  const Mat2D& matrix() const { return m_; }
  float globalAlpha = 1.0f;  // saved/restored with the state

  // ---- path ----
  void beginPath();
  void moveTo(float x, float y);
  void lineTo(float x, float y);
  void quadTo(float cx, float cy, float x, float y);
  void bezierTo(float c1x, float c1y, float c2x, float c2y, float x, float y);
  void arc(float cx, float cy, float r, float a0, float a1, bool ccw = false);
  void ellipse(float cx, float cy, float rx, float ry, float rot, float a0, float a1, bool ccw = false);
  void rect(float x, float y, float w, float h);
  void roundRect(float x, float y, float w, float h, float r);
  void closePath();

  // ---- painting ----
  void fill(ImU32 col);
  // createLinearGradient(p0 -> p1) in the current user space.
  void fillLinear(ImVec2 p0, ImVec2 p1, std::initializer_list<Stop> stops);
  void fillLinear(ImVec2 p0, ImVec2 p1, const Stop* stops, int n);
  void stroke(ImU32 col, float width, bool roundCap = false);
  void strokeLinear(ImVec2 p0, ImVec2 p1, std::initializer_list<Stop> stops, float width, bool roundCap = false);
  void fillRect(float x, float y, float w, float h, ImU32 col);
  void fillRectLinear(float x, float y, float w, float h, ImVec2 p0, ImVec2 p1, std::initializer_list<Stop> stops);
  void fillCircle(float x, float y, float r, ImU32 col);
  // createRadialGradient(x0,y0,r0, x1,y1,r1) filled over its outer circle (the
  // usual `arc(x1,y1,r1); fill()`), optionally clipped to a user-space rect (for
  // `fillRect` with a radial paint; translation-only transforms).
  void fillRadial(float x0, float y0, float r0, float x1, float y1, float r1, std::initializer_list<Stop> stops,
                  const ImVec4* clipRect = nullptr);
  // shadowBlur stand-in: a soft disc of `col` fading out at radius r.
  void glow(float x, float y, float r, ImU32 col);
  // fillText. alignX: 0 left, 0.5 centre, 1 right. Ignores rotation/scale.
  void text(std::string_view s, float x, float y, float cssPx, int weight, ImU32 col, float alignX = 0.0f,
            Baseline baseline = Baseline::Alphabetic);

  // Internal: lets a Layer flush big recordings in chunks.
  void setLayer(Layer* layer) { layer_ = layer; }

 private:
  struct Sub {
    int start;
    int count;
    bool closed;
  };
  struct State {
    Mat2D m;
    float alpha;
  };
  void startSub(ImVec2 p);
  void addPoint(ImVec2 p);
  void fillPoly(const ImVec2* pts, int n, ImU32 col);
  void emitted();
  int segmentsFor(float devRadius, float sweep) const;
  bool curOpen() const { return !subs_.empty() && !needNew_; }

  ImDrawList* dl_ = nullptr;
  ImVec2 origin_{0, 0};
  Mat2D m_;
  std::vector<State> stack_;
  std::vector<ImVec2> pts_;
  std::vector<Sub> subs_;
  bool needNew_ = true;
  ImVec2 last_{0, 0};
  std::vector<ImVec2> tmpA_, tmpB_;
  Layer* layer_ = nullptr;
};

// A recorded set of filled shapes (no text) that is replayed every frame
// through any affine transform: the stand-in for the offscreen canvases the
// TypeScript scenes paint once and blit (sakura's tree, tokyo's static city).
//
// endRecordBaked() goes one step further, like the canvas: the recording is
// rasterised once (premultiplied 8-bit "source-over", at the window's pixel
// density) into a texture, and blit() then draws a single textured quad. That
// is what keeps the big static layers cheap to draw every frame.
class Layer {
 public:
  Layer();
  ~Layer();
  Layer(const Layer&) = delete;
  Layer& operator=(const Layer&) = delete;
  // Records with canvas coordinates == layer coordinates.
  Canvas& beginRecord();
  void endRecord();
  // Ends the recording and bakes it into a texture covering the part of the
  // drawing inside `clip` (x0, y0, x1, y1 in layer coordinates).
  void endRecordBaked(ImVec4 clip);
  bool valid() const;
  void invalidate() { recorded_ = false; }
  // Replays into dl: device = m * layerPoint, every vertex alpha * alpha. When
  // `flatten` is set, colours are composited over flatten(devicePos) at that
  // alpha and drawn opaque (no overlap darkening, like canvas layer opacity).
  // A baked layer ignores `flatten`: the texture is composited at `alpha` as a
  // whole, which is already the canvas behaviour.
  using BgFn = ImU32 (*)(ImVec2 devicePos, const void* user);
  void blit(ImDrawList* dl, const Mat2D& m, float alpha, BgFn flatten = nullptr, const void* user = nullptr) const;
  void checkFlush();

 private:
  struct Chunk {
    std::vector<ImDrawVert> vtx;
    std::vector<ImDrawIdx> idx;
  };
  void flush();
  void finish();
  void releaseTexture();
  ImDrawList* list_ = nullptr;
  scene::OwnedTexture tex_;
  bool baked_ = false;  // the recording lives in tex_
  ImVec4 texRect_{0, 0, 0, 0};  // layer-space rectangle the texture covers
  Canvas canvas_;
  std::vector<Chunk> chunks_;
  bool recorded_ = false;
  ImVec2 uvWhite_{0, 0};
  ImVec4 uvLine_{0, 0, 0, 0};
  float density_ = 1.0f;
};

// Groups of shapes recorded twice — once at rest, once fully displaced — whose
// vertices move linearly with one weight per group in between. Used for
// underwater's corals, whose sway shifts every joint in proportion to a single
// sine: blending two recordings is far cheaper than re-tessellating hundreds of
// strokes and knobs every frame.
class MorphLayer {
 public:
  MorphLayer() = default;
  MorphLayer(const MorphLayer&) = delete;
  MorphLayer& operator=(const MorphLayer&) = delete;
  ~MorphLayer();
  // pass 0 = weight 0, pass 1 = weight 1. Call endGroup() after each group, in
  // the same order and with the same drawing calls in both passes.
  Canvas& beginPass(int pass);
  void endGroup();
  void endPass();
  // True once both passes are recorded with matching geometry and the atlas
  // and pixel density are unchanged.
  bool valid() const;
  void invalidate() { ok_ = false; }
  size_t groups() const { return groups_[0].size(); }
  // device = m * mix(p0, p1, w), group g's colours * alpha.
  void blitGroup(ImDrawList* dl, size_t g, const Mat2D& m, float w) const;

 private:
  struct Group {
    std::vector<ImDrawVert> vtx;
    std::vector<ImDrawIdx> idx;  // relative to the group's first vertex
  };
  ImDrawList* list_ = nullptr;
  Canvas canvas_;
  int pass_ = -1;
  std::vector<Group> groups_[2];
  bool ok_ = false;
  ImVec2 uvWhite_{0, 0};
  ImVec4 uvLine_{0, 0, 0, 0};
  float density_ = 1.0f;
};

}  // namespace shiba::ui::themes_b
