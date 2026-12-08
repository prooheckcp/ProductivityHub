#include "canvas.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "shiba/ui/fonts.hpp"

namespace shiba::ui::themes_b {

float Mat2D::scale() const { return std::sqrt(std::fabs(a * d - b * c)); }

namespace {

inline int ch(ImU32 c, int shift) { return static_cast<int>((c >> shift) & 0xFF); }

inline float cross(ImVec2 o, ImVec2 a, ImVec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

// Sutherland–Hodgman against the half-plane  sign * (dot(p, dir) - k) >= 0.
void clipHalf(const std::vector<ImVec2>& in, std::vector<ImVec2>& out, ImVec2 dir, float k, float sign) {
  out.clear();
  const size_t n = in.size();
  if (n == 0) return;
  for (size_t i = 0; i < n; ++i) {
    const ImVec2 a = in[i];
    const ImVec2 b = in[(i + 1) % n];
    const float da = sign * (a.x * dir.x + a.y * dir.y - k);
    const float db = sign * (b.x * dir.x + b.y * dir.y - k);
    if (da >= 0) out.push_back(a);
    if ((da >= 0) != (db >= 0)) {
      const float t = da / (da - db);
      out.push_back(ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t));
    }
  }
}

}  // namespace

ImU32 lerpColor(ImU32 a, ImU32 b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto m = [&](int s) { return static_cast<ImU32>(ch(a, s) + (ch(b, s) - ch(a, s)) * t + 0.5f) << s; };
  return m(IM_COL32_R_SHIFT) | m(IM_COL32_G_SHIFT) | m(IM_COL32_B_SHIFT) | m(IM_COL32_A_SHIFT);
}

ImU32 mulAlpha(ImU32 c, float alpha) {
  const float a = std::clamp(ch(c, IM_COL32_A_SHIFT) * alpha, 0.0f, 255.0f);
  return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
}

ImU32 sampleStops(const Stop* s, int n, float t) {
  if (n <= 0) return 0;
  if (t <= s[0].t) return s[0].col;
  for (int i = 1; i < n; ++i) {
    if (t <= s[i].t) {
      const float span = s[i].t - s[i - 1].t;
      return lerpColor(s[i - 1].col, s[i].col, span > 0 ? (t - s[i - 1].t) / span : 1.0f);
    }
  }
  return s[n - 1].col;
}

// ---- Canvas: state -------------------------------------------------------------------

void Canvas::begin(ImDrawList* dl, ImVec2 origin) {
  dl_ = dl;
  origin_ = origin;
  m_ = Mat2D{1, 0, 0, 1, origin.x, origin.y};
  stack_.clear();
  globalAlpha = 1.0f;
  beginPath();
}

void Canvas::save() { stack_.push_back({m_, globalAlpha}); }
void Canvas::restore() {
  if (stack_.empty()) return;
  m_ = stack_.back().m;
  globalAlpha = stack_.back().alpha;
  stack_.pop_back();
}
void Canvas::translate(float x, float y) { m_ = m_.mul(Mat2D{1, 0, 0, 1, x, y}); }
void Canvas::rotate(float r) {
  const float c = std::cos(r), s = std::sin(r);
  m_ = m_.mul(Mat2D{c, s, -s, c, 0, 0});
}
void Canvas::scale(float sx, float sy) { m_ = m_.mul(Mat2D{sx, 0, 0, sy, 0, 0}); }
void Canvas::transform(float a, float b, float c, float d, float e, float f) { m_ = m_.mul(Mat2D{a, b, c, d, e, f}); }
void Canvas::resetTransform() { m_ = Mat2D{1, 0, 0, 1, origin_.x, origin_.y}; }

// ---- Canvas: path --------------------------------------------------------------------

void Canvas::beginPath() {
  pts_.clear();
  subs_.clear();
  needNew_ = true;
}

void Canvas::startSub(ImVec2 p) {
  subs_.push_back({static_cast<int>(pts_.size()), 1, false});
  pts_.push_back(p);
  needNew_ = false;
  last_ = p;
}

void Canvas::addPoint(ImVec2 p) {
  if (!curOpen()) {
    startSub(p);
    return;
  }
  pts_.push_back(p);
  subs_.back().count++;
  last_ = p;
}

void Canvas::moveTo(float x, float y) { startSub(m_.apply(x, y)); }
void Canvas::lineTo(float x, float y) { addPoint(m_.apply(x, y)); }

void Canvas::quadTo(float cx, float cy, float x, float y) {
  if (!curOpen()) startSub(m_.apply(cx, cy));
  const ImVec2 p0 = last_, p1 = m_.apply(cx, cy), p2 = m_.apply(x, y);
  const float len = std::hypot(p1.x - p0.x, p1.y - p0.y) + std::hypot(p2.x - p1.x, p2.y - p1.y);
  const int n = std::clamp(static_cast<int>(len / 5.0f), 3, 40);
  for (int i = 1; i <= n; ++i) {
    const float t = static_cast<float>(i) / n, u = 1 - t;
    addPoint(ImVec2(u * u * p0.x + 2 * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2 * u * t * p1.y + t * t * p2.y));
  }
}

void Canvas::bezierTo(float c1x, float c1y, float c2x, float c2y, float x, float y) {
  if (!curOpen()) startSub(m_.apply(c1x, c1y));
  const ImVec2 p0 = last_, p1 = m_.apply(c1x, c1y), p2 = m_.apply(c2x, c2y), p3 = m_.apply(x, y);
  const float len = std::hypot(p1.x - p0.x, p1.y - p0.y) + std::hypot(p2.x - p1.x, p2.y - p1.y) +
                    std::hypot(p3.x - p2.x, p3.y - p2.y);
  const int n = std::clamp(static_cast<int>(len / 5.0f), 3, 40);
  for (int i = 1; i <= n; ++i) {
    const float t = static_cast<float>(i) / n, u = 1 - t;
    const float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    addPoint(ImVec2(a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y));
  }
}

int Canvas::segmentsFor(float r, float sweep) const {
  const float full = std::clamp(4.0f * std::sqrt(std::max(r, 0.0f)) + 4.0f, 8.0f, 96.0f);
  return std::max(2, static_cast<int>(std::ceil(full * std::fabs(sweep) / kTau)));
}

void Canvas::ellipse(float cx, float cy, float rx, float ry, float rot, float a0, float a1, bool ccw) {
  // Canvas sweep rules: a full turn or more draws the whole ellipse.
  float sweep = a1 - a0;
  bool full = false;
  if (!ccw) {
    if (sweep >= kTau) { sweep = kTau; full = true; }
    else { sweep = std::fmod(sweep, kTau); if (sweep < 0) sweep += kTau; }
  } else {
    if (-sweep >= kTau) { sweep = -kTau; full = true; }
    else { sweep = std::fmod(sweep, kTau); if (sweep > 0) sweep -= kTau; }
  }
  const float cr = std::cos(rot), sr = std::sin(rot);
  auto at = [&](float a) {
    const float ex = rx * std::cos(a), ey = ry * std::sin(a);
    return m_.apply(cx + ex * cr - ey * sr, cy + ex * sr + ey * cr);
  };
  const int n = segmentsFor(std::max(rx, ry) * m_.scale(), sweep);
  const ImVec2 first = at(a0);
  // A whole circle after other geometry starts its own shape: canvas would join
  // it with a zero-area line, which looks identical, but a joined outline is not
  // a simple polygon and the triangulator wants simple ones.
  if (!curOpen() || (full && subs_.back().count > 1)) startSub(first);
  else addPoint(first);
  for (int i = 1; i <= n; ++i) {
    if (full && i == n) break;  // the closing point duplicates the first
    addPoint(at(a0 + sweep * static_cast<float>(i) / n));
  }
}

void Canvas::arc(float cx, float cy, float r, float a0, float a1, bool ccw) { ellipse(cx, cy, r, r, 0, a0, a1, ccw); }

void Canvas::rect(float x, float y, float w, float h) {
  moveTo(x, y);
  lineTo(x + w, y);
  lineTo(x + w, y + h);
  lineTo(x, y + h);
  closePath();
}

void Canvas::roundRect(float x, float y, float w, float h, float r) {
  r = std::min(r, std::min(w, h) * 0.5f);
  moveTo(x + r, y);
  arc(x + w - r, y + r, r, -kPi / 2, 0);
  arc(x + w - r, y + h - r, r, 0, kPi / 2);
  arc(x + r, y + h - r, r, kPi / 2, kPi);
  arc(x + r, y + r, r, kPi, kPi * 1.5f);
  closePath();
}

void Canvas::closePath() {
  if (subs_.empty() || needNew_) return;
  subs_.back().closed = true;
  needNew_ = true;
  last_ = pts_[subs_.back().start];
}

// ---- Canvas: painting -------------------------------------------------------------------

void Canvas::emitted() {
  if (layer_) layer_->checkFlush();
}

void Canvas::fillPoly(const ImVec2* in, int n, ImU32 col) {
  if (n < 3 || (col & IM_COL32_A_MASK) == 0) return;
  tmpA_.clear();
  for (int i = 0; i < n; ++i) {
    const ImVec2 p = in[i];
    if (!tmpA_.empty() && std::fabs(tmpA_.back().x - p.x) < 0.01f && std::fabs(tmpA_.back().y - p.y) < 0.01f) continue;
    tmpA_.push_back(p);
  }
  while (tmpA_.size() > 2 && std::fabs(tmpA_.back().x - tmpA_[0].x) < 0.01f && std::fabs(tmpA_.back().y - tmpA_[0].y) < 0.01f)
    tmpA_.pop_back();
  const int m = static_cast<int>(tmpA_.size());
  if (m < 3) return;
  float area = 0;
  for (int i = 0; i < m; ++i) {
    const ImVec2 a = tmpA_[i], b = tmpA_[(i + 1) % m];
    area += a.x * b.y - b.x * a.y;
  }
  if (std::fabs(area) < 0.01f) return;
  if (area < 0) std::reverse(tmpA_.begin(), tmpA_.end());  // ImGui wants clockwise (screen space)
  bool convex = true;
  for (int i = 0; i < m && convex; ++i)
    if (cross(tmpA_[i], tmpA_[(i + 1) % m], tmpA_[(i + 2) % m]) < -1e-3f) convex = false;
  if (convex) dl_->AddConvexPolyFilled(tmpA_.data(), m, col);
  else dl_->AddConcavePolyFilled(tmpA_.data(), m, col);
  emitted();
}

void Canvas::fill(ImU32 col) {
  col = mulAlpha(col, globalAlpha);
  for (const Sub& s : subs_) fillPoly(&pts_[s.start], s.count, col);
}

void Canvas::fillLinear(ImVec2 p0, ImVec2 p1, std::initializer_list<Stop> stops) {
  fillLinear(p0, p1, stops.begin(), static_cast<int>(stops.size()));
}

void Canvas::fillLinear(ImVec2 u0, ImVec2 u1, const Stop* stops, int ns) {
  if (ns <= 0) return;
  const ImVec2 p0 = m_.apply(u0), p1 = m_.apply(u1);
  ImVec2 d(p1.x - p0.x, p1.y - p0.y);
  const float len2 = d.x * d.x + d.y * d.y;
  if (len2 < 1e-6f) {
    fill(stops[ns - 1].col);
    return;
  }
  // t(p) = dot(p, dir) - k, with dir = d / len2.
  const ImVec2 dir(d.x / len2, d.y / len2);
  const float k = p0.x * dir.x + p0.y * dir.y;
  std::vector<ImVec2> poly, half;
  for (const Sub& s : subs_) {
    if (s.count < 3) continue;
    float tmin = 1e30f, tmax = -1e30f;
    for (int i = 0; i < s.count; ++i) {
      const ImVec2 p = pts_[s.start + i];
      const float t = p.x * dir.x + p.y * dir.y - k;
      tmin = std::min(tmin, t);
      tmax = std::max(tmax, t);
    }
    // Bands between stops: colour is linear in t inside each, so per-vertex
    // colours are exact once the polygon is cut at the stop positions.
    int bands = 0;
    for (int b = 0; b <= ns; ++b) {
      const float lo = b == 0 ? -1e30f : stops[b - 1].t;
      const float hi = b == ns ? 1e30f : stops[b].t;
      if (hi > tmin && lo < tmax && hi > lo) ++bands;
    }
    const bool aaOff = bands > 1;
    if (aaOff) dl_->PushDrawFlag(ImDrawFlags_AAFill, false);
    for (int b = 0; b <= ns; ++b) {
      const float lo = b == 0 ? -1e30f : stops[b - 1].t;
      const float hi = b == ns ? 1e30f : stops[b].t;
      if (!(hi > tmin && lo < tmax && hi > lo)) continue;
      const ImU32 cl = sampleStops(stops, ns, std::max(lo, tmin));
      const ImU32 chh = sampleStops(stops, ns, std::min(hi, tmax));
      if ((cl & IM_COL32_A_MASK) == 0 && (chh & IM_COL32_A_MASK) == 0) continue;
      poly.assign(pts_.begin() + s.start, pts_.begin() + s.start + s.count);
      if (lo > tmin) {
        clipHalf(poly, half, dir, k + lo, 1.0f);
        poly.swap(half);
      }
      if (hi < tmax) {
        clipHalf(poly, half, dir, k + hi, -1.0f);
        poly.swap(half);
      }
      if (poly.size() < 3) continue;
      const int v0 = dl_->VtxBuffer.Size;
      Layer* keep = layer_;
      layer_ = nullptr;  // flush only after recolouring
      fillPoly(poly.data(), static_cast<int>(poly.size()), IM_COL32_WHITE);
      layer_ = keep;
      for (int v = v0; v < dl_->VtxBuffer.Size; ++v) {
        ImDrawVert& vx = dl_->VtxBuffer.Data[v];
        const float t = vx.pos.x * dir.x + vx.pos.y * dir.y - k;
        const float fa = ch(vx.col, IM_COL32_A_SHIFT) / 255.0f;
        vx.col = mulAlpha(sampleStops(stops, ns, t), fa * globalAlpha);
      }
      emitted();
    }
    if (aaOff) dl_->PopDrawFlag();
  }
}

void Canvas::stroke(ImU32 col, float width, bool roundCap) {
  col = mulAlpha(col, globalAlpha);
  if ((col & IM_COL32_A_MASK) == 0) return;
  const float w = width * m_.scale();
  for (const Sub& s : subs_) {
    if (s.count < 2) continue;
    ImDrawFlags flags = s.closed ? ImDrawFlags_Closed : ImDrawFlags_AALineEnds;
    dl_->AddPolyline(&pts_[s.start], s.count, col, w, flags);
    if (roundCap && !s.closed && w > 1.5f) {
      const float r = w * 0.5f;
      const int n = segmentsFor(r, kTau);
      for (const ImVec2 c : {pts_[s.start], pts_[s.start + s.count - 1]}) {
        tmpB_.clear();
        for (int i = 0; i < n; ++i) {
          const float a = kTau * i / n;
          tmpB_.push_back(ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
        }
        dl_->AddConvexPolyFilled(tmpB_.data(), n, col);
      }
    }
    emitted();
  }
}

void Canvas::strokeLinear(ImVec2 u0, ImVec2 u1, std::initializer_list<Stop> stops, float width, bool roundCap) {
  const ImVec2 p0 = m_.apply(u0), p1 = m_.apply(u1);
  const ImVec2 d(p1.x - p0.x, p1.y - p0.y);
  const float len2 = std::max(d.x * d.x + d.y * d.y, 1e-6f);
  const int v0 = dl_->VtxBuffer.Size;
  Layer* keep = layer_;
  layer_ = nullptr;
  const float savedAlpha = globalAlpha;
  globalAlpha = 1.0f;
  stroke(IM_COL32_WHITE, width, roundCap);
  globalAlpha = savedAlpha;
  layer_ = keep;
  for (int v = v0; v < dl_->VtxBuffer.Size; ++v) {
    ImDrawVert& vx = dl_->VtxBuffer.Data[v];
    const float t = ((vx.pos.x - p0.x) * d.x + (vx.pos.y - p0.y) * d.y) / len2;
    const float fa = ch(vx.col, IM_COL32_A_SHIFT) / 255.0f;
    vx.col = mulAlpha(sampleStops(stops.begin(), static_cast<int>(stops.size()), t), fa * globalAlpha);
  }
  emitted();
}

void Canvas::fillRect(float x, float y, float w, float h, ImU32 col) {
  beginPath();
  rect(x, y, w, h);
  fill(col);
  beginPath();
}

void Canvas::fillRectLinear(float x, float y, float w, float h, ImVec2 p0, ImVec2 p1, std::initializer_list<Stop> stops) {
  beginPath();
  rect(x, y, w, h);
  fillLinear(p0, p1, stops);
  beginPath();
}

void Canvas::fillCircle(float x, float y, float r, ImU32 col) {
  // Fast path for the many dots (stars, flakes, pellets, knobs): any affine
  // image of a circle is convex, so skip the generic path clean-up and checks.
  beginPath();
  col = mulAlpha(col, globalAlpha);
  const float rs = r * m_.scale();
  if ((col & IM_COL32_A_MASK) == 0 || rs < 0.05f) return;
  const int n = rs < 1.5f ? 6 : segmentsFor(rs, kTau);
  // ImGui wants clockwise on screen; a mirroring transform flips the order.
  const float dir = (m_.a * m_.d - m_.b * m_.c) < 0 ? -1.0f : 1.0f;
  tmpA_.resize(n);
  for (int i = 0; i < n; ++i) {
    const float a = dir * kTau * i / n;
    tmpA_[i] = m_.apply(x + std::cos(a) * r, y + std::sin(a) * r);
  }
  dl_->AddConvexPolyFilled(tmpA_.data(), n, col);
  emitted();
}

void Canvas::fillRadial(float x0, float y0, float r0, float x1, float y1, float r1, std::initializer_list<Stop> stopsIn,
                        const ImVec4* clip) {
  const Stop* stops = stopsIn.begin();
  const int ns = static_cast<int>(stopsIn.size());
  if (ns == 0 || r1 <= 0) return;
  const float sc = m_.scale();
  const ImVec2 c0 = m_.apply(x0, y0), c1 = m_.apply(x1, y1);
  const float dr0 = r0 * sc, dr1 = r1 * sc;
  float ts[12];
  int nt = 0;
  ts[nt++] = 0.0f;
  for (int i = 0; i < ns && nt < 11; ++i)
    if (stops[i].t > 0.0f && stops[i].t < 1.0f && stops[i].t > ts[nt - 1] + 1e-4f) ts[nt++] = stops[i].t;
  ts[nt++] = 1.0f;
  const int seg = segmentsFor(dr1, kTau);
  const ImU32 outer = mulAlpha(sampleStops(stops, ns, 1.0f), globalAlpha);
  const bool fringe = (outer & IM_COL32_A_MASK) != 0;
  const bool inner = dr0 > 0.3f;
  const int rings = (nt - 1) + (fringe ? 1 : 0);
  const int vtxCount = (inner ? 1 : 0) + seg * (rings + 1);
  const int idxCount = (inner ? seg * 3 : 0) + seg * 6 * rings;
  if (clip) dl_->PushClipRect(m_.apply(clip->x, clip->y), m_.apply(clip->z, clip->w), true);
  dl_->PrimReserve(idxCount, vtxCount);
  const ImVec2 uv = dl_->_Data->TexUvWhitePixel;
  ImDrawVert* vw = dl_->_VtxWritePtr;
  ImDrawIdx* iw = dl_->_IdxWritePtr;
  const unsigned base = dl_->_VtxCurrentIdx;
  unsigned cur = 0;
  auto ring = [&](ImVec2 c, float r, ImU32 col) {
    for (int i = 0; i < seg; ++i) {
      const float a = kTau * i / seg;
      vw->pos = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
      vw->uv = uv;
      vw->col = col;
      ++vw;
    }
  };
  auto at = [&](float t) {
    return std::make_pair(ImVec2(c0.x + (c1.x - c0.x) * t, c0.y + (c1.y - c0.y) * t), dr0 + (dr1 - dr0) * t);
  };
  if (inner) {
    const ImU32 col0 = mulAlpha(sampleStops(stops, ns, 0.0f), globalAlpha);
    vw->pos = c0;
    vw->uv = uv;
    vw->col = col0;
    ++vw;
    ring(c0, dr0, col0);
    for (int i = 0; i < seg; ++i) {
      iw[0] = static_cast<ImDrawIdx>(base);
      iw[1] = static_cast<ImDrawIdx>(base + 1 + i);
      iw[2] = static_cast<ImDrawIdx>(base + 1 + (i + 1) % seg);
      iw += 3;
    }
    cur = 1;
  } else {
    // First ring collapses onto the start centre.
  }
  // Ring 0 at t = 0 (for !inner it is the centre point repeated).
  const unsigned firstRing = cur;
  if (inner) {
    // reuse the rim written above as ring 0
  } else {
    auto [c, r] = at(0.0f);
    ring(c, r, mulAlpha(sampleStops(stops, ns, 0.0f), globalAlpha));
  }
  unsigned prev = firstRing;
  unsigned next = firstRing + seg;
  for (int k = 1; k <= rings; ++k) {
    if (k < nt) {
      auto [c, r] = at(ts[k]);
      ring(c, r, mulAlpha(sampleStops(stops, ns, ts[k]), globalAlpha));
    } else {
      ring(c1, dr1 + dl_->_FringeScale, outer & ~IM_COL32_A_MASK);  // 1px anti-aliasing fringe
    }
    for (int i = 0; i < seg; ++i) {
      const unsigned a = base + prev + i, b = base + prev + (i + 1) % seg;
      const unsigned c = base + next + i, d = base + next + (i + 1) % seg;
      iw[0] = static_cast<ImDrawIdx>(a);
      iw[1] = static_cast<ImDrawIdx>(b);
      iw[2] = static_cast<ImDrawIdx>(d);
      iw[3] = static_cast<ImDrawIdx>(a);
      iw[4] = static_cast<ImDrawIdx>(d);
      iw[5] = static_cast<ImDrawIdx>(c);
      iw += 6;
    }
    prev = next;
    next += seg;
  }
  dl_->_VtxWritePtr = vw;
  dl_->_IdxWritePtr = iw;
  dl_->_VtxCurrentIdx += static_cast<unsigned>(vtxCount);
  if (clip) dl_->PopClipRect();
  emitted();
}

void Canvas::glow(float x, float y, float r, ImU32 col) {
  const ImU32 clear = col & ~IM_COL32_A_MASK;
  fillRadial(x, y, 0, x, y, r, {{0.0f, col}, {0.35f, mulAlpha(col, 0.45f)}, {1.0f, clear}});
}

void Canvas::text(std::string_view s, float x, float y, float cssPx, int weight, ImU32 col, float alignX, Baseline bl) {
  col = mulAlpha(col, globalAlpha);
  if (s.empty() || (col & IM_COL32_A_MASK) == 0) return;
  ImFont* f = font(weight);
  if (f == nullptr) return;
  const float size = imguiSize(f, cssPx * m_.scale());
  ImFontBaked* baked = f->GetFontBaked(size);
  const float asc = baked ? baked->Ascent : size * 0.8f;
  const float desc = baked ? baked->Descent : -size * 0.2f;
  const ImVec2 p = m_.apply(x, y);
  const float w = f->CalcTextSizeA(size, FLT_MAX, 0.0f, s.data(), s.data() + s.size()).x;
  float top = p.y - asc;
  if (bl == Baseline::Middle) top = p.y - (asc - desc) * 0.5f;
  else if (bl == Baseline::Top) top = p.y;
  dl_->AddText(f, size, ImVec2(p.x - w * alignX, top), col, s.data(), s.data() + s.size());
}

// ---- Layer -----------------------------------------------------------------------------

// ---- Baked layer textures ----------------------------------------------------------------

namespace {

// Textures queued for destruction: ImGui hands them to the backend, which
// marks them Destroyed a frame later; only then can they be freed.
std::vector<ImTextureData*>& dyingTextures() {
  static std::vector<ImTextureData*> v;
  return v;
}
// Freshly created textures whose CPU pixels can go once they are uploaded.
std::vector<ImTextureData*>& uploadingTextures() {
  static std::vector<ImTextureData*> v;
  return v;
}

void pumpTextures() {
  auto& up = uploadingTextures();
  for (size_t i = 0; i < up.size();) {
    if (up[i]->Status == ImTextureStatus_OK) {
      up[i]->DestroyPixels();
      up.erase(up.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
  auto& dying = dyingTextures();
  for (size_t i = 0; i < dying.size();) {
    if (dying[i]->Status == ImTextureStatus_Destroyed) {
      ImGui::UnregisterUserTexture(dying[i]);
      delete dying[i];
      dying.erase(dying.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
}

// Bilinear sample of the font atlas (white pixel, baked AA line ramps).
struct AtlasSampler {
  const unsigned char* px = nullptr;
  int w = 0, h = 0, bpp = 4;
  void at(int x, int y, float out[4]) const {
    x = std::clamp(x, 0, w - 1);
    y = std::clamp(y, 0, h - 1);
    const unsigned char* p = px + (static_cast<size_t>(y) * w + x) * bpp;
    if (bpp == 1) {
      out[0] = out[1] = out[2] = 1.0f;
      out[3] = p[0] / 255.0f;
    } else {
      for (int k = 0; k < 4; ++k) out[k] = p[k] / 255.0f;
    }
  }
  void sample(float u, float v, float out[4]) const {
    if (px == nullptr) {
      out[0] = out[1] = out[2] = out[3] = 1.0f;
      return;
    }
    const float fx = u * w - 0.5f, fy = v * h - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - x0, ty = fy - y0;
    float a[4], b[4], c[4], d[4];
    at(x0, y0, a);
    at(x0 + 1, y0, b);
    at(x0, y0 + 1, c);
    at(x0 + 1, y0 + 1, d);
    for (int k = 0; k < 4; ++k)
      out[k] = (a[k] * (1 - tx) + b[k] * tx) * (1 - ty) + (c[k] * (1 - tx) + d[k] * tx) * ty;
  }
};

// Premultiplied RGBA8 target, composited "source-over" like a canvas backing store.
struct RasterTarget {
  std::vector<unsigned char> px;
  int w = 0, h = 0;
  float ox = 0, oy = 0, scale = 1;  // pixel = (layer - origin) * scale
  const AtlasSampler* atlas = nullptr;

  void blend(int x, int y, const float c[4]) {
    unsigned char* d = &px[(static_cast<size_t>(y) * w + x) * 4];
    const float a = std::clamp(c[3], 0.0f, 1.0f);
    if (a <= 0.0f) return;
    const float keep = 1.0f - a;
    for (int k = 0; k < 3; ++k)
      d[k] = static_cast<unsigned char>(std::min(255.0f, std::clamp(c[k], 0.0f, 1.0f) * a * 255.0f + d[k] * keep + 0.5f));
    d[3] = static_cast<unsigned char>(std::min(255.0f, a * 255.0f + d[3] * keep + 0.5f));
  }

  void triangle(const ImDrawVert& va, const ImDrawVert& vb, const ImDrawVert& vc) {
    const ImDrawVert* v[3] = {&va, &vb, &vc};
    ImVec2 p[3];
    for (int i = 0; i < 3; ++i) p[i] = ImVec2((v[i]->pos.x - ox) * scale, (v[i]->pos.y - oy) * scale);
    float area = cross(p[0], p[1], p[2]);
    if (std::fabs(area) < 1e-6f) return;
    if (area < 0) {
      std::swap(p[1], p[2]);
      std::swap(v[1], v[2]);
      area = -area;
    }
    // Per-vertex straight colour, and whether the atlas must be sampled.
    float col[3][4];
    for (int i = 0; i < 3; ++i)
      for (int k = 0; k < 4; ++k) col[i][k] = ch(v[i]->col, k * 8) / 255.0f;
    const bool sameUv = v[0]->uv.x == v[1]->uv.x && v[0]->uv.x == v[2]->uv.x && v[0]->uv.y == v[1]->uv.y &&
                        v[0]->uv.y == v[2]->uv.y;
    float texConst[4] = {1, 1, 1, 1};
    if (sameUv) atlas->sample(v[0]->uv.x, v[0]->uv.y, texConst);

    const int y0 = std::max(0, static_cast<int>(std::floor(std::min({p[0].y, p[1].y, p[2].y}))));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({p[0].y, p[1].y, p[2].y}))));
    const int xMin = std::max(0, static_cast<int>(std::floor(std::min({p[0].x, p[1].x, p[2].x}))));
    const int xMax = std::min(w - 1, static_cast<int>(std::ceil(std::max({p[0].x, p[1].x, p[2].x}))));
    if (y0 > y1 || xMin > xMax) return;
    // Edge i is opposite vertex i: e_i(q) = cross(p[j], p[k], q), j=i+1, k=i+2.
    // Shared edges: a pixel centre exactly on an edge belongs to one side only.
    struct Edge {
      float ax, ay, dx, dy;
      bool bias;
    } e[3];
    for (int i = 0; i < 3; ++i) {
      const ImVec2 a = p[(i + 1) % 3], b = p[(i + 2) % 3];
      e[i] = {a.x, a.y, b.x - a.x, b.y - a.y, (b.y - a.y) > 0 || ((b.y - a.y) == 0 && (b.x - a.x) < 0)};
    }
    const float inv = 1.0f / area;
    for (int y = y0; y <= y1; ++y) {
      const float qy = y + 0.5f;
      // Each edge function is linear in x on this row: w = A*x + B.
      float lo = static_cast<float>(xMin), hi = static_cast<float>(xMax) + 1.0f;
      float A[3], B[3];
      bool empty = false;
      for (int i = 0; i < 3; ++i) {
        A[i] = -e[i].dy;
        B[i] = e[i].dx * (qy - e[i].ay) + e[i].dy * e[i].ax;
        if (A[i] > 0) lo = std::max(lo, -B[i] / A[i] - 1.0f);
        else if (A[i] < 0) hi = std::min(hi, -B[i] / A[i] + 1.0f);
        else if (B[i] < 0) empty = true;
      }
      if (empty) continue;
      const int xa = std::max(xMin, static_cast<int>(std::floor(lo))), xb = std::min(xMax, static_cast<int>(std::ceil(hi)));
      for (int x = xa; x <= xb; ++x) {
        const float qx = x + 0.5f;
        float l[3];
        bool in = true;
        for (int i = 0; i < 3 && in; ++i) {
          l[i] = A[i] * qx + B[i];
          in = l[i] > 0 || (l[i] == 0 && e[i].bias);
        }
        if (!in) continue;
        const float b0 = l[0] * inv, b1 = l[1] * inv, b2 = 1.0f - b0 - b1;
        float c[4];
        for (int k = 0; k < 4; ++k) c[k] = col[0][k] * b0 + col[1][k] * b1 + col[2][k] * b2;
        float t[4];
        if (sameUv) {
          for (int k = 0; k < 4; ++k) t[k] = texConst[k];
        } else {
          atlas->sample(v[0]->uv.x * b0 + v[1]->uv.x * b1 + v[2]->uv.x * b2,
                        v[0]->uv.y * b0 + v[1]->uv.y * b1 + v[2]->uv.y * b2, t);
        }
        for (int k = 0; k < 4; ++k) c[k] *= t[k];
        blend(x, y, c);
      }
    }
  }
};

}  // namespace

Layer::Layer() = default;
Layer::~Layer() {
  if (list_) IM_DELETE(list_);
  releaseTexture();
}

void Layer::releaseTexture() {
  if (tex_ == nullptr) return;
  std::erase(uploadingTextures(), tex_);
  if (ImGui::GetCurrentContext() == nullptr) {
    // Exit: the backend already released every texture with the context.
    delete tex_;
  } else {
    tex_->WantDestroyNextFrame = true;
    dyingTextures().push_back(tex_);
  }
  tex_ = nullptr;
}

Canvas& Layer::beginRecord() {
  if (list_ == nullptr) list_ = IM_NEW(ImDrawList)(ImGui::GetDrawListSharedData());
  chunks_.clear();
  list_->_ResetForNewFrame();
  ImDrawList* bg = ImGui::GetBackgroundDrawList();
  list_->_SetPixelDensity(bg->_InvFringeScale);
  list_->PushClipRectFullScreen();
  list_->PushTexture(ImGui::GetIO().Fonts->TexRef);
  // Plain indices (chunks are flushed well under 64k vertices) and no baked
  // round-corner textures, whose UVs could move when the atlas grows.
  list_->PushDrawFlag(ImDrawFlags_UseVtxOffset, false);
  list_->PushDrawFlag(ImDrawFlags_UseTexForRoundCorners, false);
  canvas_.begin(list_, ImVec2(0, 0));
  canvas_.setLayer(this);
  return canvas_;
}

void Layer::flush() {
  if (list_->VtxBuffer.Size == 0) return;
  Chunk c;
  c.vtx.assign(list_->VtxBuffer.Data, list_->VtxBuffer.Data + list_->VtxBuffer.Size);
  c.idx.assign(list_->IdxBuffer.Data, list_->IdxBuffer.Data + list_->IdxBuffer.Size);
  chunks_.push_back(std::move(c));
  // Reset the buffers but keep the command/clip/texture state.
  list_->VtxBuffer.resize(0);
  list_->IdxBuffer.resize(0);
  list_->_VtxCurrentIdx = 0;
  list_->_VtxWritePtr = list_->VtxBuffer.Data;
  list_->_IdxWritePtr = list_->IdxBuffer.Data;
  list_->CmdBuffer.back().IdxOffset = 0;
  list_->CmdBuffer.back().ElemCount = 0;
}

void Layer::checkFlush() {
  if (list_ && list_->VtxBuffer.Size > 40000) flush();
}

void Layer::endRecord() {
  releaseTexture();
  finish();
}

void Layer::endRecordBaked(ImVec4 clip) {
  releaseTexture();
  const float density = list_->_InvFringeScale;
  finish();
  // Bounds of the drawing inside the clip, snapped out to whole device pixels.
  float x0 = FLT_MAX, y0 = FLT_MAX, x1 = -FLT_MAX, y1 = -FLT_MAX;
  for (const Chunk& c : chunks_)
    for (const ImDrawVert& v : c.vtx) {
      x0 = std::min(x0, v.pos.x);
      y0 = std::min(y0, v.pos.y);
      x1 = std::max(x1, v.pos.x);
      y1 = std::max(y1, v.pos.y);
    }
  x0 = std::max(x0, clip.x);
  y0 = std::max(y0, clip.y);
  x1 = std::min(x1, clip.z);
  y1 = std::min(y1, clip.w);
  if (x1 <= x0 || y1 <= y0) {
    chunks_.clear();
    return;
  }
  x0 = std::floor(x0 * density - 1) / density;
  y0 = std::floor(y0 * density - 1) / density;
  x1 = std::ceil(x1 * density + 1) / density;
  y1 = std::ceil(y1 * density + 1) / density;

  RasterTarget rt;
  rt.w = std::clamp(static_cast<int>(std::lround((x1 - x0) * density)), 1, 8192);
  rt.h = std::clamp(static_cast<int>(std::lround((y1 - y0) * density)), 1, 8192);
  rt.ox = x0;
  rt.oy = y0;
  rt.scale = density;
  rt.px.assign(static_cast<size_t>(rt.w) * rt.h * 4, 0);
  AtlasSampler atlas;
  if (ImTextureData* at = ImGui::GetIO().Fonts->TexData; at != nullptr && at->Pixels != nullptr) {
    atlas.px = at->Pixels;
    atlas.w = at->Width;
    atlas.h = at->Height;
    atlas.bpp = at->BytesPerPixel;
  }
  rt.atlas = &atlas;
  for (const Chunk& c : chunks_)
    for (size_t i = 0; i + 2 < c.idx.size(); i += 3) rt.triangle(c.vtx[c.idx[i]], c.vtx[c.idx[i + 1]], c.vtx[c.idx[i + 2]]);
  chunks_.clear();
  chunks_.shrink_to_fit();

  // Straight alpha for ImGui's blending; fully transparent texels borrow a
  // neighbour's colour so linear filtering does not pull dark fringes in.
  auto* tex = new ImTextureData();
  tex->Create(ImTextureFormat_RGBA32, rt.w, rt.h);
  unsigned char* out = tex->Pixels;
  const size_t n = static_cast<size_t>(rt.w) * rt.h;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char* s = &rt.px[i * 4];
    unsigned char* d = &out[i * 4];
    const int a = s[3];
    if (a == 0) {
      d[0] = d[1] = d[2] = d[3] = 0;
      continue;
    }
    for (int k = 0; k < 3; ++k) d[k] = static_cast<unsigned char>(std::min(255, (s[k] * 255 + a / 2) / a));
    d[3] = static_cast<unsigned char>(a);
  }
  for (int y = 0; y < rt.h; ++y)
    for (int x = 0; x < rt.w; ++x) {
      unsigned char* d = &out[(static_cast<size_t>(y) * rt.w + x) * 4];
      if (d[3] != 0) continue;
      int sum[3] = {0, 0, 0}, cnt = 0;
      const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
      for (int k = 0; k < 4; ++k) {
        if (nx[k] < 0 || ny[k] < 0 || nx[k] >= rt.w || ny[k] >= rt.h) continue;
        const unsigned char* q = &rt.px[(static_cast<size_t>(ny[k]) * rt.w + nx[k]) * 4];
        if (q[3] == 0) continue;
        for (int c = 0; c < 3; ++c) sum[c] += (q[c] * 255 + q[3] / 2) / q[3];
        ++cnt;
      }
      if (cnt > 0)
        for (int c = 0; c < 3; ++c) d[c] = static_cast<unsigned char>(std::min(255, sum[c] / cnt));
    }
  tex->UseColors = true;
  tex->UsedRect = ImTextureRect{0, 0, static_cast<unsigned short>(rt.w), static_cast<unsigned short>(rt.h)};
  ImGui::RegisterUserTexture(tex);
  uploadingTextures().push_back(tex);
  tex_ = tex;
  texRect_ = ImVec4(x0, y0, x1, y1);
}

void Layer::finish() {
  flush();
  canvas_.setLayer(nullptr);
  const ImDrawListSharedData* sd = ImGui::GetDrawListSharedData();
  uvWhite_ = sd->TexUvWhitePixel;
  uvLine_ = sd->TexUvLines[1];
  density_ = list_->_InvFringeScale;
  // The draw list registers itself with ImGui's shared data; release it now so
  // nothing outlives the ImGui context at exit.
  IM_DELETE(list_);
  list_ = nullptr;
  recorded_ = true;
}

bool Layer::valid() const {
  pumpTextures();
  if (!recorded_) return false;
  if (tex_ != nullptr)  // baked: independent of the atlas, not of the pixel density
    return ImGui::GetBackgroundDrawList()->_InvFringeScale == density_ && tex_->Status != ImTextureStatus_Destroyed;
  // Atlas growth moves the white pixel and the line textures: re-record then.
  const ImDrawListSharedData* sd = ImGui::GetDrawListSharedData();
  const ImVec4 l = sd->TexUvLines[1];
  return sd->TexUvWhitePixel.x == uvWhite_.x && sd->TexUvWhitePixel.y == uvWhite_.y && l.x == uvLine_.x &&
         l.y == uvLine_.y && l.z == uvLine_.z && ImGui::GetBackgroundDrawList()->_InvFringeScale == density_;
}

void Layer::blit(ImDrawList* dl, const Mat2D& m, float alpha, BgFn flatten, const void* user) const {
  if (tex_ != nullptr) {
    const int a = std::clamp(static_cast<int>(alpha * 255.0f + 0.5f), 0, 255);
    if (a == 0) return;
    const ImVec4 r = texRect_;
    dl->AddImageQuad(tex_->GetTexRef(), m.apply(r.x, r.y), m.apply(r.z, r.y), m.apply(r.z, r.w), m.apply(r.x, r.w),
                     ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), IM_COL32(255, 255, 255, a));
    return;
  }
  for (const Chunk& c : chunks_) {
    const int nv = static_cast<int>(c.vtx.size());
    const int ni = static_cast<int>(c.idx.size());
    dl->PrimReserve(ni, nv);
    const unsigned base = dl->_VtxCurrentIdx;
    ImDrawVert* vw = dl->_VtxWritePtr;
    for (int i = 0; i < nv; ++i) {
      const ImDrawVert& s = c.vtx[i];
      vw[i].pos = m.apply(s.pos);
      vw[i].uv = s.uv;
      if (flatten) {
        const float a = ch(s.col, IM_COL32_A_SHIFT) / 255.0f;
        const ImU32 over = lerpColor(flatten(vw[i].pos, user), s.col | IM_COL32_A_MASK, alpha);
        vw[i].col = mulAlpha(over | IM_COL32_A_MASK, a);
      } else {
        vw[i].col = mulAlpha(s.col, alpha);
      }
    }
    ImDrawIdx* iw = dl->_IdxWritePtr;
    for (int i = 0; i < ni; ++i) iw[i] = static_cast<ImDrawIdx>(c.idx[i] + base);
    dl->_VtxWritePtr += nv;
    dl->_IdxWritePtr += ni;
    dl->_VtxCurrentIdx += static_cast<unsigned>(nv);
  }
}

// ---- MorphLayer --------------------------------------------------------------------------

MorphLayer::~MorphLayer() {
  if (list_) IM_DELETE(list_);
}

Canvas& MorphLayer::beginPass(int pass) {
  pass_ = pass;
  ok_ = false;
  groups_[pass].clear();
  if (list_ == nullptr) list_ = IM_NEW(ImDrawList)(ImGui::GetDrawListSharedData());
  list_->_ResetForNewFrame();
  list_->_SetPixelDensity(ImGui::GetBackgroundDrawList()->_InvFringeScale);
  list_->PushClipRectFullScreen();
  list_->PushTexture(ImGui::GetIO().Fonts->TexRef);
  list_->PushDrawFlag(ImDrawFlags_UseVtxOffset, false);
  list_->PushDrawFlag(ImDrawFlags_UseTexForRoundCorners, false);
  canvas_.begin(list_, ImVec2(0, 0));
  return canvas_;
}

void MorphLayer::endGroup() {
  Group g;
  g.vtx.assign(list_->VtxBuffer.Data, list_->VtxBuffer.Data + list_->VtxBuffer.Size);
  g.idx.assign(list_->IdxBuffer.Data, list_->IdxBuffer.Data + list_->IdxBuffer.Size);
  groups_[pass_].push_back(std::move(g));
  list_->VtxBuffer.resize(0);
  list_->IdxBuffer.resize(0);
  list_->_VtxCurrentIdx = 0;
  list_->_VtxWritePtr = list_->VtxBuffer.Data;
  list_->_IdxWritePtr = list_->IdxBuffer.Data;
  list_->CmdBuffer.back().IdxOffset = 0;
  list_->CmdBuffer.back().ElemCount = 0;
}

void MorphLayer::endPass() {
  density_ = list_->_InvFringeScale;
  IM_DELETE(list_);
  list_ = nullptr;
  const ImDrawListSharedData* sd = ImGui::GetDrawListSharedData();
  uvWhite_ = sd->TexUvWhitePixel;
  uvLine_ = sd->TexUvLines[1];
  ok_ = false;
  if (pass_ == 1 && groups_[0].size() == groups_[1].size()) {
    ok_ = true;
    for (size_t i = 0; i < groups_[0].size() && ok_; ++i)
      ok_ = groups_[0][i].vtx.size() == groups_[1][i].vtx.size() && groups_[0][i].idx == groups_[1][i].idx;
  }
  pass_ = -1;
}

bool MorphLayer::valid() const {
  if (!ok_) return false;
  const ImDrawListSharedData* sd = ImGui::GetDrawListSharedData();
  const ImVec4 l = sd->TexUvLines[1];
  return sd->TexUvWhitePixel.x == uvWhite_.x && sd->TexUvWhitePixel.y == uvWhite_.y && l.x == uvLine_.x &&
         l.y == uvLine_.y && l.z == uvLine_.z && ImGui::GetBackgroundDrawList()->_InvFringeScale == density_;
}

void MorphLayer::blitGroup(ImDrawList* dl, size_t g, const Mat2D& m, float w) const {
  const Group& a = groups_[0][g];
  const Group& b = groups_[1][g];
  const int nv = static_cast<int>(a.vtx.size());
  const int ni = static_cast<int>(a.idx.size());
  if (nv == 0) return;
  dl->PrimReserve(ni, nv);
  const unsigned base = dl->_VtxCurrentIdx;
  ImDrawVert* vw = dl->_VtxWritePtr;
  for (int i = 0; i < nv; ++i) {
    const ImVec2 p0 = a.vtx[i].pos, p1 = b.vtx[i].pos;
    vw[i].pos = m.apply(p0.x + (p1.x - p0.x) * w, p0.y + (p1.y - p0.y) * w);
    vw[i].uv = a.vtx[i].uv;
    vw[i].col = a.vtx[i].col;
  }
  ImDrawIdx* iw = dl->_IdxWritePtr;
  for (int i = 0; i < ni; ++i) iw[i] = static_cast<ImDrawIdx>(a.idx[i] + base);
  dl->_VtxWritePtr += nv;
  dl->_IdxWritePtr += ni;
  dl->_VtxCurrentIdx += static_cast<unsigned>(nv);
}

}  // namespace shiba::ui::themes_b
