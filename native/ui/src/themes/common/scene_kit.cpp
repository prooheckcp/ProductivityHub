#include "themes/common/scene_kit.hpp"

#include <imgui_internal.h>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <map>
#include <memory>
#include <random>

#include "shiba/core/main_queue.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::scene {

// ---- Randomness ---------------------------------------------------------------------

double random() {
  static std::mt19937_64 gen{std::random_device{}()};
  static std::uniform_real_distribution<double> dist(0.0, 1.0);
  return dist(gen);
}

// ---- Colours ------------------------------------------------------------------------

ImU32 hsl(float h, float s, float l, float a) {
  h = std::fmod(h, 360.0f);
  if (h < 0) h += 360.0f;
  s = std::clamp(s / 100.0f, 0.0f, 1.0f);
  l = std::clamp(l / 100.0f, 0.0f, 1.0f);
  auto f = [&](float n) {
    const float k = std::fmod(n + h / 30.0f, 12.0f);
    const float aa = s * std::min(l, 1.0f - l);
    return l - aa * std::max(-1.0f, std::min({k - 3.0f, 9.0f - k, 1.0f}));
  };
  auto to8 = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return rgbaf(to8(f(0)), to8(f(8)), to8(f(4)), a);
}

ImU32 alphaMul(ImU32 c, float a) {
  a = std::clamp(a, 0.0f, 1.0f);
  const int al = static_cast<int>(((c >> IM_COL32_A_SHIFT) & 0xFF) * a + 0.5f);
  return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(al) << IM_COL32_A_SHIFT);
}

ImU32 css(std::string_view h, float alpha) { return alphaMul(ui::hex(h), alpha); }

// ---- Easing ------------------------------------------------------------------------------

float cubicBezier(float x1, float y1, float x2, float y2, float t) {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  auto bx = [&](float u) { return ((1 - 3 * x2 + 3 * x1) * u + (3 * x2 - 6 * x1)) * u * u + 3 * x1 * u; };
  auto by = [&](float u) { return ((1 - 3 * y2 + 3 * y1) * u + (3 * y2 - 6 * y1)) * u * u + 3 * y1 * u; };
  auto dbx = [&](float u) { return 3 * (1 - 3 * x2 + 3 * x1) * u * u + 2 * (3 * x2 - 6 * x1) * u + 3 * x1; };
  float u = t;
  for (int i = 0; i < 8; ++i) {
    const float x = bx(u) - t;
    if (std::fabs(x) < 1e-5f) break;
    const float d = dbx(u);
    if (std::fabs(d) < 1e-6f) break;
    u -= x / d;
  }
  if (u < 0 || u > 1 || std::fabs(bx(u) - t) > 1e-3f) {  // bisection fallback
    float lo = 0, hi = 1;
    u = t;
    for (int i = 0; i < 30; ++i) {
      const float x = bx(u);
      if (std::fabs(x - t) < 1e-6f) break;
      (x < t ? lo : hi) = u;
      u = (lo + hi) * 0.5f;
    }
  }
  return by(u);
}

float keyframes(std::initializer_list<Key> keys, float p, EaseFn ease) {
  const Key* k = keys.begin();
  const size_t n = keys.size();
  if (n == 0) return 0;
  if (p <= k[0].at) return k[0].value;
  for (size_t i = 0; i + 1 < n; ++i) {
    if (p <= k[i + 1].at) {
      const float span = k[i + 1].at - k[i].at;
      float local = span > 0 ? (p - k[i].at) / span : 1.0f;
      if (ease) local = ease(local);
      return k[i].value + (k[i + 1].value - k[i].value) * local;
    }
  }
  return k[n - 1].value;
}

float loopProgress(double time, float duration, float delay) {
  const double t = time - delay;
  if (t < 0 && delay > 0) return 0.0f;
  double p = std::fmod(t, static_cast<double>(duration));
  if (p < 0) p += duration;
  return static_cast<float>(p / duration);
}

int FixedStep::advance(float dt) {
  acc += dt;
  int n = static_cast<int>(acc / step);
  acc -= n * static_cast<double>(step);
  if (n > maxSteps) {
    n = maxSteps;
    acc = 0.0;
  }
  return n;
}

// ---- Xform -----------------------------------------------------------------------------

float Xform::scale() const { return std::sqrt(std::fabs(det())); }

void Xform::translate(float x, float y) {
  e += a * x + c * y;
  f += b * x + d * y;
}

void Xform::rotate(float r) {
  const float cs = std::cos(r), sn = std::sin(r);
  const float na = a * cs + c * sn, nb = b * cs + d * sn;
  const float nc = -a * sn + c * cs, nd = -b * sn + d * cs;
  a = na;
  b = nb;
  c = nc;
  d = nd;
}

void Xform::scaleBy(float sx, float sy) {
  a *= sx;
  b *= sx;
  c *= sy;
  d *= sy;
}

// ---- Painter ---------------------------------------------------------------------------

namespace {

float signedArea(const std::vector<ImVec2>& p) {
  double s = 0;
  for (size_t i = 0, n = p.size(); i < n; ++i) {
    const ImVec2& a = p[i];
    const ImVec2& b = p[(i + 1) % n];
    s += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
  }
  return static_cast<float>(s * 0.5);
}

ImVec2 norm(ImVec2 v) {
  const float l = std::sqrt(v.x * v.x + v.y * v.y);
  return l > 1e-6f ? ImVec2(v.x / l, v.y / l) : ImVec2(1, 0);
}

// Half disc of radius r centred on p, bulging along unit direction dir.
void halfDisc(ImDrawList* dl, ImVec2 p, ImVec2 dir, float r, ImU32 col) {
  if (r < 0.3f) return;
  const int n = std::clamp(static_cast<int>(r * 1.2f) + 3, 3, 16);
  std::vector<ImVec2> pts;
  pts.reserve(n + 1);
  const float base = std::atan2(dir.y, dir.x) - kPi * 0.5f;
  for (int i = 0; i <= n; ++i) {
    const float t = base + kPi * static_cast<float>(i) / n;
    pts.emplace_back(p.x + std::cos(t) * r, p.y + std::sin(t) * r);
  }
  if (signedArea(pts) < 0) std::reverse(pts.begin(), pts.end());
  dl->AddConvexPolyFilled(pts.data(), static_cast<int>(pts.size()), col);
}

}  // namespace

Painter::Painter(ImDrawList* d, ImVec2 origin) : dl(d) { xf_.translate(origin.x, origin.y); }

void Painter::save() {
  xfStack_.push_back(xf_);
  alphaStack_.push_back(globalAlpha);
}

void Painter::restore() {
  if (xfStack_.empty()) return;
  xf_ = xfStack_.back();
  xfStack_.pop_back();
  globalAlpha = alphaStack_.back();
  alphaStack_.pop_back();
}

void Painter::beginPath() {
  subs_.clear();
  hasCurrent_ = false;
}

void Painter::moveTo(float x, float y) {
  subs_.push_back(Sub{});
  subs_.back().pts.push_back(xf_.apply(ImVec2(x, y)));
  lastLocal_ = subStartLocal_ = ImVec2(x, y);
  hasCurrent_ = true;
}

void Painter::addWorld(ImVec2 p) {
  if (subs_.empty() || subs_.back().closed) {
    Sub s;
    if (!subs_.empty() && !subs_.back().pts.empty()) s.pts.push_back(subs_.back().pts.front());
    subs_.push_back(std::move(s));
  }
  subs_.back().pts.push_back(p);
}

void Painter::ensureSub(ImVec2 worldPt, ImVec2 localPt) {
  if (!hasCurrent_) {
    subs_.push_back(Sub{});
    subs_.back().pts.push_back(worldPt);
    subStartLocal_ = localPt;
    hasCurrent_ = true;
  } else {
    addWorld(worldPt);
  }
}

void Painter::lineTo(float x, float y) {
  if (!hasCurrent_) {
    moveTo(x, y);
    return;
  }
  addWorld(xf_.apply(ImVec2(x, y)));
  lastLocal_ = ImVec2(x, y);
}

// Max distance between a curve and its flattened polyline, in points.
constexpr float kCurveTol = 0.3f;

void Painter::quadraticCurveTo(float cx, float cy, float x, float y) {
  if (!hasCurrent_) moveTo(cx, cy);
  const ImVec2 p0 = lastLocal_;
  const ImVec2 w0 = xf_.apply(p0), w1 = xf_.apply(ImVec2(cx, cy)), w2 = xf_.apply(ImVec2(x, y));
  // Flatness-based count: chord error <= |w0 - 2 w1 + w2| / (4 n^2) <= kCurveTol.
  const float d = std::hypot(w0.x - 2 * w1.x + w2.x, w0.y - 2 * w1.y + w2.y);
  const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt(d / (4 * kCurveTol)))), 2, 32);
  for (int i = 1; i <= n; ++i) {
    const float t = static_cast<float>(i) / n, u = 1 - t;
    addWorld(ImVec2(u * u * w0.x + 2 * u * t * w1.x + t * t * w2.x, u * u * w0.y + 2 * u * t * w1.y + t * t * w2.y));
  }
  lastLocal_ = ImVec2(x, y);
}

void Painter::bezierCurveTo(float c1x, float c1y, float c2x, float c2y, float x, float y) {
  if (!hasCurrent_) moveTo(c1x, c1y);
  const ImVec2 w0 = xf_.apply(lastLocal_), w1 = xf_.apply(ImVec2(c1x, c1y)), w2 = xf_.apply(ImVec2(c2x, c2y)),
               w3 = xf_.apply(ImVec2(x, y));
  // Flatness-based count: chord error <= 3 max|second difference| / (4 n^2) <= kCurveTol.
  const float d = std::max(std::hypot(w0.x - 2 * w1.x + w2.x, w0.y - 2 * w1.y + w2.y),
                           std::hypot(w1.x - 2 * w2.x + w3.x, w1.y - 2 * w2.y + w3.y));
  const int n = std::clamp(static_cast<int>(std::ceil(std::sqrt(3 * d / (4 * kCurveTol)))), 2, 40);
  for (int i = 1; i <= n; ++i) {
    const float t = static_cast<float>(i) / n, u = 1 - t;
    const float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
    addWorld(ImVec2(b0 * w0.x + b1 * w1.x + b2 * w2.x + b3 * w3.x, b0 * w0.y + b1 * w1.y + b2 * w2.y + b3 * w3.y));
  }
  lastLocal_ = ImVec2(x, y);
}

int Painter::segmentsFor(float worldRadius, float sweep) const {
  // Segments for a max chord error of ~0.35 pt (0.7 device px on Retina):
  // enough for smooth edges without flooding the renderer with vertices.
  constexpr float kTol = 0.35f;
  const float r = std::max(worldRadius, kTol * 2.0f);
  const int full = std::clamp(static_cast<int>(std::ceil(kPi / std::acos(1.0f - kTol / r))), 8, 64);
  return std::max(2, static_cast<int>(std::ceil(full * std::fabs(sweep) / (2 * kPi))));
}

void Painter::arc(float cx, float cy, float r, float a0, float a1, bool ccw) { ellipse(cx, cy, r, r, 0, a0, a1, ccw); }

void Painter::ellipse(float cx, float cy, float rx, float ry, float rot, float a0, float a1, bool ccw) {
  constexpr float kTau = 2 * kPi;
  float sweep;
  if (!ccw) {
    sweep = a1 - a0 >= kTau ? kTau : std::fmod(a1 - a0, kTau);
    if (sweep < 0) sweep += kTau;
  } else {
    sweep = a0 - a1 >= kTau ? -kTau : -std::fmod(a0 - a1, kTau);
    if (sweep > 0) sweep -= kTau;
  }
  const float worldR = std::max(rx, ry) * xf_.scale();
  const int n = segmentsFor(worldR, sweep);
  const float cr = std::cos(rot), sr = std::sin(rot);
  for (int i = 0; i <= n; ++i) {
    const float t = a0 + sweep * static_cast<float>(i) / n;
    const float ex = rx * std::cos(t), ey = ry * std::sin(t);
    const ImVec2 local(cx + ex * cr - ey * sr, cy + ex * sr + ey * cr);
    const ImVec2 w = xf_.apply(local);
    if (i == 0) ensureSub(w, local);
    else addWorld(w);
    lastLocal_ = local;
  }
}

void Painter::rect(float x, float y, float w, float h) {
  moveTo(x, y);
  lineTo(x + w, y);
  lineTo(x + w, y + h);
  lineTo(x, y + h);
  closePath();
}

void Painter::closePath() {
  if (subs_.empty()) return;
  subs_.back().closed = true;
  lastLocal_ = subStartLocal_;  // canvas: the current point returns to the subpath start
}

void Painter::fillPoly(const std::vector<ImVec2>& in, ImU32 col, bool concave) {
  if (in.size() < 3 || ((col >> IM_COL32_A_SHIFT) & 0xFF) == 0) return;
  std::vector<ImVec2> pts;
  pts.reserve(in.size());
  for (const ImVec2& p : in)
    if (pts.empty() || std::fabs(pts.back().x - p.x) > 1e-3f || std::fabs(pts.back().y - p.y) > 1e-3f) pts.push_back(p);
  while (pts.size() > 2 && std::fabs(pts.back().x - pts.front().x) < 1e-3f && std::fabs(pts.back().y - pts.front().y) < 1e-3f)
    pts.pop_back();
  if (pts.size() < 3) return;
  const float area = signedArea(pts);
  if (std::fabs(area) < 1e-3f) return;
  if (area < 0) std::reverse(pts.begin(), pts.end());
  if (concave) dl->AddConcavePolyFilled(pts.data(), static_cast<int>(pts.size()), col);
  else dl->AddConvexPolyFilled(pts.data(), static_cast<int>(pts.size()), col);
}

void Painter::fill(ImU32 col, bool concave) {
  col = alphaMul(col, globalAlpha);
  for (const Sub& s : subs_) fillPoly(s.pts, col, concave);
}

void Painter::fillLinear(float x0, float y0, float x1, float y1, std::span<const GradientStop2> stops, bool concave) {
  const int start = dl->VtxBuffer.Size;
  const ImU32 white = alphaMul(IM_COL32_WHITE, globalAlpha);
  for (const Sub& s : subs_) fillPoly(s.pts, white, concave);
  shadeLinear(dl, start, xf_.apply(ImVec2(x0, y0)), xf_.apply(ImVec2(x1, y1)), stops);
}

void Painter::stroke(ImU32 col, float width, LineCap cap) {
  col = alphaMul(col, globalAlpha);
  float w = width * xf_.scale();
  if (w < 1.0f) {
    col = alphaMul(col, std::max(w, 0.05f));
    w = 1.0f;
  }
  for (const Sub& s : subs_) {
    if (s.pts.size() < 2) continue;
    if (s.pts.size() == 2 && !s.closed) {
      // A single segment: one convex capsule/quad, so alpha never doubles.
      const ImVec2 a = s.pts[0], b = s.pts[1];
      const ImVec2 d = norm(ImVec2(b.x - a.x, b.y - a.y));
      const ImVec2 n(-d.y, d.x);
      const float r = w * 0.5f;
      std::vector<ImVec2> pts;
      if (cap == LineCap::Round) {
        const int k = std::clamp(static_cast<int>(r * 1.2f) + 2, 2, 12);
        const float base = std::atan2(d.y, d.x);
        for (int i = 0; i <= k; ++i) {
          const float t = base - kPi * 0.5f + kPi * static_cast<float>(i) / k;
          pts.emplace_back(b.x + std::cos(t) * r, b.y + std::sin(t) * r);
        }
        for (int i = 0; i <= k; ++i) {
          const float t = base + kPi * 0.5f + kPi * static_cast<float>(i) / k;
          pts.emplace_back(a.x + std::cos(t) * r, a.y + std::sin(t) * r);
        }
      } else {
        pts = {ImVec2(a.x + n.x * r, a.y + n.y * r), ImVec2(b.x + n.x * r, b.y + n.y * r), ImVec2(b.x - n.x * r, b.y - n.y * r),
               ImVec2(a.x - n.x * r, a.y - n.y * r)};
      }
      fillPoly(pts, col, false);
      continue;
    }
    dl->AddPolyline(s.pts.data(), static_cast<int>(s.pts.size()), col, w,
                  s.closed ? ImDrawFlags_Closed : (cap == LineCap::Round ? 0 : ImDrawFlags_AALineEnds));
    if (cap == LineCap::Round && !s.closed) {
      const size_t n = s.pts.size();
      halfDisc(dl, s.pts[n - 1], norm(ImVec2(s.pts[n - 1].x - s.pts[n - 2].x, s.pts[n - 1].y - s.pts[n - 2].y)), w * 0.5f, col);
      halfDisc(dl, s.pts[0], norm(ImVec2(s.pts[0].x - s.pts[1].x, s.pts[0].y - s.pts[1].y)), w * 0.5f, col);
    }
  }
}

void Painter::fillRect(float x, float y, float w, float h, ImU32 col) {
  if (w <= 0 || h <= 0) return;
  beginPath();
  rect(x, y, w, h);
  fill(col);
}

void Painter::strokeRect(float x, float y, float w, float h, ImU32 col, float width) {
  beginPath();
  rect(x, y, w, h);
  stroke(col, width);
}

void Painter::fillCircle(float cx, float cy, float r, ImU32 col) {
  if (r <= 0) return;
  beginPath();
  arc(cx, cy, r, 0, 2 * kPi);
  fill(col);
}

void Painter::fillEllipse(float cx, float cy, float rx, float ry, float rot, ImU32 col) {
  if (rx <= 0 || ry <= 0) return;
  beginPath();
  ellipse(cx, cy, rx, ry, rot, 0, 2 * kPi);
  fill(col);
}

void Painter::strokeLine(float x0, float y0, float x1, float y1, ImU32 col, float width, LineCap cap) {
  beginPath();
  moveTo(x0, y0);
  lineTo(x1, y1);
  stroke(col, width, cap);
}

// ---- Vertex post-processing ----------------------------------------------------------

void multiplyAlpha(ImDrawList* dl, int vtxStart, float alpha) {
  if (alpha >= 0.999f) return;
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].col = alphaMul(dl->VtxBuffer[i].col, alpha);
}

ImU32 gradientAt(std::span<const GradientStop2> stops, float t) {
  if (stops.empty()) return 0;
  if (t <= stops.front().pos) return stops.front().color;
  if (t >= stops.back().pos) return stops.back().color;
  for (size_t i = 0; i + 1 < stops.size(); ++i) {
    if (t <= stops[i + 1].pos) {
      const float span = stops[i + 1].pos - stops[i].pos;
      const float k = span > 0 ? (t - stops[i].pos) / span : 1.0f;
      // Canvas interpolates in premultiplied space; mixing colour and alpha
      // separately with premultiplied weights matches it.
      const ImVec4 a = ImGui::ColorConvertU32ToFloat4(stops[i].color);
      const ImVec4 b = ImGui::ColorConvertU32ToFloat4(stops[i + 1].color);
      const float al = a.w + (b.w - a.w) * k;
      ImVec4 out(0, 0, 0, al);
      if (al > 1e-5f) {
        out.x = (a.x * a.w * (1 - k) + b.x * b.w * k) / al;
        out.y = (a.y * a.w * (1 - k) + b.y * b.w * k) / al;
        out.z = (a.z * a.w * (1 - k) + b.z * b.w * k) / al;
      }
      return ImGui::ColorConvertFloat4ToU32(out);
    }
  }
  return stops.back().color;
}

void shadeLinear(ImDrawList* dl, int vtxStart, ImVec2 p0, ImVec2 p1, std::span<const GradientStop2> stops) {
  const ImVec2 g(p1.x - p0.x, p1.y - p0.y);
  const float len2 = g.x * g.x + g.y * g.y;
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float t = len2 > 0 ? ((v.pos.x - p0.x) * g.x + (v.pos.y - p0.y) * g.y) / len2 : 0.0f;
    const float coverage = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    v.col = alphaMul(gradientAt(stops, t), coverage);
  }
}

void transformVertices(ImDrawList* dl, int vtxStart, const Xform& xf) {
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos = xf.apply(dl->VtxBuffer[i].pos);
}

// ---- StaticLayer ----------------------------------------------------------------------

bool StaticLayer::replay(ImDrawList* dl, ImVec2 origin, float width, float height) {
  if (!valid_ || width != width_ || height != height_) return false;
  // The atlas can grow or be recreated, moving the white pixel / line UVs.
  const ImDrawListSharedData* sd = dl->_Data;
  if (sd->TexUvWhitePixel.x != uvWhite_.x || sd->TexUvWhitePixel.y != uvWhite_.y) return false;
  if (sd->TexUvLines) {
    const ImVec4 l = sd->TexUvLines[1];
    if (l.x != uvLine_.x || l.y != uvLine_.y || l.z != uvLine_.z || l.w != uvLine_.w) return false;
  }
  if (dl->_CmdHeader.TexRef._TexData != texData_ || dl->_CmdHeader.TexRef._TexID != texId_) return false;
  if (vtx_.empty()) return true;

  const ImVec2 d(origin.x - origin_.x, origin.y - origin_.y);
  dl->PrimReserve(static_cast<int>(idx_.size()), static_cast<int>(vtx_.size()));
  const unsigned base = dl->_VtxCurrentIdx;
  ImDrawVert* vw = dl->_VtxWritePtr;
  for (const ImDrawVert& v : vtx_) {
    *vw = v;
    vw->pos.x += d.x;
    vw->pos.y += d.y;
    ++vw;
  }
  ImDrawIdx* iw = dl->_IdxWritePtr;
  for (ImDrawIdx i : idx_) *iw++ = static_cast<ImDrawIdx>(i + base);
  dl->_VtxWritePtr = vw;
  dl->_IdxWritePtr = iw;
  dl->_VtxCurrentIdx += static_cast<unsigned>(vtx_.size());
  return true;
}

int StaticLayer::begin(ImDrawList* dl) {
  cmd0_ = dl->CmdBuffer.Size;
  idx0_ = dl->IdxBuffer.Size;
  base0_ = dl->_VtxCurrentIdx;
  return dl->VtxBuffer.Size;
}

void StaticLayer::end(ImDrawList* dl, int vtx0, ImVec2 origin, float width, float height) {
  valid_ = false;
  // A new draw command (texture change, 16-bit index wrap) would need its own
  // header on replay; keep drawing live in that case.
  if (dl->CmdBuffer.Size != cmd0_) return;
  vtx_.assign(dl->VtxBuffer.Data + vtx0, dl->VtxBuffer.Data + dl->VtxBuffer.Size);
  idx_.resize(dl->IdxBuffer.Size - idx0_);
  for (size_t i = 0; i < idx_.size(); ++i) idx_[i] = static_cast<ImDrawIdx>(dl->IdxBuffer[idx0_ + static_cast<int>(i)] - base0_);
  width_ = width;
  height_ = height;
  origin_ = origin;
  uvWhite_ = dl->_Data->TexUvWhitePixel;
  uvLine_ = dl->_Data->TexUvLines ? dl->_Data->TexUvLines[1] : ImVec4(0, 0, 0, 0);
  texData_ = dl->_CmdHeader.TexRef._TexData;
  texId_ = dl->_CmdHeader.TexRef._TexID;
  valid_ = true;
}

// ---- Fonts ---------------------------------------------------------------------------

namespace {

struct FontSlot {
  bool requested = false;
  SceneFont font;
};

std::map<std::pair<int, int>, FontSlot>& fontSlots() {
  static std::map<std::pair<int, int>, FontSlot> m;
  return m;
}

std::vector<std::unique_ptr<platform::MappedFile>>& mappings() {
  static std::vector<std::unique_ptr<platform::MappedFile>> v;
  return v;
}

bool fontDebug() {
  static const bool on = std::getenv("SHIBA_FONT_DEBUG") != nullptr;
  return on;
}

std::string stripDot(std::string s) { return (!s.empty() && s[0] == '.') ? s.substr(1) : s; }

// Face index (with named instance in the high 16 bits, FreeType style) whose
// PostScript name matches; falls back to face 0. Also reports the box scale.
unsigned resolveFaceNo(const platform::MappedFile& file, const std::string& postScriptName, float& boxScale) {
  static FT_Library lib = [] {
    FT_Library l = nullptr;
    FT_Init_FreeType(&l);
    return l;
  }();
  boxScale = 1.2f;
  FT_Face face = nullptr;
  if (lib == nullptr || FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), -1, &face) != 0) return 0;
  const FT_Long faces = face->num_faces;
  FT_Done_Face(face);
  const std::string want = stripDot(postScriptName);
  unsigned best = 0;
  bool found = false;
  for (FT_Long i = 0; i < faces && !found; ++i) {
    if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), i, &face) != 0) continue;
    const long instances = face->style_flags >> 16;
    auto check = [&](FT_Face f, unsigned idx) {
      const char* ps = FT_Get_Postscript_Name(f);
      const bool match = ps != nullptr && stripDot(ps) == want;
      if (fontDebug()) std::fprintf(stderr, "[scene-fonts] face %u ps=%s match=%d\n", idx, ps ? ps : "?", match ? 1 : 0);
      if (match || idx == 0) {
        best = idx;
        boxScale = f->units_per_EM > 0 ? static_cast<float>(f->ascender - f->descender) / f->units_per_EM : 1.2f;
      }
      return match;
    };
    found = check(face, static_cast<unsigned>(i));
    FT_Done_Face(face);
    for (long n = 1; n <= instances && !found; ++n) {
      const FT_Long idx = static_cast<FT_Long>(i | (n << 16));
      FT_Face inst = nullptr;
      if (FT_New_Memory_Face(lib, file.data(), static_cast<FT_Long>(file.size()), idx, &inst) != 0) continue;
      found = check(inst, static_cast<unsigned>(idx));
      FT_Done_Face(inst);
    }
  }
  return best;
}

// platform::systemFontPath(Mono) finds no file on current macOS (the monospaced
// system font has no URL), so scenes fall back to well-known monospace faces.
// Menlo is also what Chromium renders for the themes' '"SF Mono", Menlo' stack.
std::optional<platform::FontFace> fallbackMono(int weight) {
  struct Candidate {
    const char* path;
    const char* regular;
    const char* bold;
  };
  static constexpr Candidate kCandidates[] = {
      {"/System/Library/Fonts/Menlo.ttc", "Menlo-Regular", "Menlo-Bold"},
      {"C:/Windows/Fonts/consola.ttf", "Consolas", "Consolas"},
      {"C:/Windows/Fonts/consolab.ttf", "Consolas-Bold", "Consolas-Bold"},
      {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "DejaVuSansMono", "DejaVuSansMono"},
  };
  const bool bold = weight >= 600;
  for (const Candidate& c : kCandidates) {
    if (bold && std::strstr(c.path, "consola.ttf") != nullptr) continue;
    if (!bold && std::strstr(c.path, "consolab.ttf") != nullptr) continue;
    if (FILE* f = std::fopen(c.path, "rb")) {
      std::fclose(f);
      platform::FontFace face;
      face.path = c.path;
      face.postScriptName = bold ? c.bold : c.regular;
      face.weight = weight;
      return face;
    }
  }
  return std::nullopt;
}

void loadSceneFont(platform::FontRole role, int weight) {
  FontSlot& slot = fontSlots()[{static_cast<int>(role), weight}];
  auto ff = platform::systemFontPath(role, weight);
  if (!ff && role == platform::FontRole::Mono) ff = fallbackMono(weight);
  if (!ff) ff = platform::systemFontPath(platform::FontRole::Sans, weight);
  if (!ff) return;
  auto file = platform::MappedFile::open(ff->path);
  if (!file) return;
  float boxScale = 1.2f;
  const unsigned faceNo = resolveFaceNo(*file, ff->postScriptName, boxScale);
  ImFontConfig cfg;
  cfg.FontData = const_cast<unsigned char*>(file->data());
  cfg.FontDataSize = static_cast<int>(file->size());
  cfg.FontDataOwnedByAtlas = false;
  cfg.FontNo = faceNo;
  cfg.SizePixels = 16.0f * boxScale;
  std::snprintf(cfg.Name, sizeof cfg.Name, "scene:%s", stripDot(ff->postScriptName).substr(0, 24).c_str());
  ImFont* f = ImGui::GetIO().Fonts->AddFont(&cfg);
  if (fontDebug())
    std::fprintf(stderr, "[scene-fonts] role %d weight %d -> %s face %u (%s)\n", static_cast<int>(role), weight, ff->path.c_str(),
                 faceNo, f ? "ok" : "failed");
  mappings().push_back(std::move(file));
  slot.font.font = f;
  slot.font.boxScale = boxScale;
  requestRedraw();
}

}  // namespace

float SceneFont::ascent(float cssPx) const {
  if (!font) return cssPx * 0.8f;
  ImFontBaked* b = font->GetFontBaked(imguiSize(cssPx));
  return b ? b->Ascent : cssPx * 0.8f;
}

float SceneFont::width(float cssPx, std::string_view text, float letterSpacing) const {
  ImFont* f = font ? font : ui::font(400);
  const float size = font ? imguiSize(cssPx) : ui::imguiSize(f, cssPx);
  float w = f->CalcTextSizeA(size, FLT_MAX, 0.0f, text.data(), text.data() + text.size()).x;
  if (letterSpacing != 0.0f) {
    int count = 0;
    for (const char* s = text.data(); s < text.data() + text.size();) {
      unsigned int c = 0;
      s += ImTextCharFromUtf8(&c, s, text.data() + text.size());
      ++count;
    }
    w += letterSpacing * count;
  }
  return w;
}

SceneFont sceneFont(platform::FontRole role, int cssWeight) {
  FontSlot& slot = fontSlots()[{static_cast<int>(role), cssWeight}];
  if (!slot.requested) {
    slot.requested = true;
    // The atlas must not change mid-frame: load before the next one starts.
    core::MainQueue::instance().post([role, cssWeight] { loadSceneFont(role, cssWeight); });
  }
  return slot.font;
}

void drawText(ImDrawList* dl, const SceneFont& sf, float cssPx, ImVec2 pos, ImU32 col, std::string_view text,
              float letterSpacing) {
  ImFont* f = sf.font ? sf.font : ui::font(400);
  const float size = sf.font ? sf.imguiSize(cssPx) : ui::imguiSize(f, cssPx);
  const char* b = text.data();
  const char* e = b + text.size();
  if (letterSpacing == 0.0f) {
    dl->AddText(f, size, pos, col, b, e);
    return;
  }
  float x = pos.x;
  for (const char* s = b; s < e;) {
    unsigned int c = 0;
    const int len = ImTextCharFromUtf8(&c, s, e);
    if (len <= 0) break;
    dl->AddText(f, size, ImVec2(x, pos.y), col, s, s + len);
    x += f->CalcTextSizeA(size, FLT_MAX, 0.0f, s, s + len).x + letterSpacing;
    s += len;
  }
}

void fillText(ImDrawList* dl, const SceneFont& sf, float cssPx, float x, float baselineY, ImU32 col, std::string_view text,
              int align) {
  float w = 0;
  if (align >= 0) w = sf.width(cssPx, text);
  const float left = align < 0 ? x : (align == 0 ? x - w * 0.5f : x - w);
  float asc;
  if (sf.font) asc = sf.ascent(cssPx);
  else {
    ImFont* f = ui::font(400);
    ImFontBaked* bk = f->GetFontBaked(ui::imguiSize(f, cssPx));
    asc = bk ? bk->Ascent : cssPx * 0.8f;
  }
  drawText(dl, sf, cssPx, ImVec2(left, baselineY - asc), col, text);
}

}  // namespace shiba::ui::scene
