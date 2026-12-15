#include "shiba/ui/draw.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "shiba/ui/fonts.hpp"

namespace shiba::ui {
namespace {

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto ch = [&](int shift) {
    const float x = static_cast<float>((a >> shift) & 0xFF);
    const float y = static_cast<float>((b >> shift) & 0xFF);
    return static_cast<ImU32>(std::lround(x + (y - x) * t)) << shift;
  };
  return ch(IM_COL32_R_SHIFT) | ch(IM_COL32_G_SHIFT) | ch(IM_COL32_B_SHIFT) | ch(IM_COL32_A_SHIFT);
}

// Colour at position t along a stop list (CSS clamps outside the first/last stop).
ImU32 colorAt(std::span<const GradientStop> stops, float t) {
  if (stops.empty()) return 0;
  if (t <= stops.front().pos) return stops.front().color;
  for (size_t i = 1; i < stops.size(); ++i) {
    if (t <= stops[i].pos) {
      const float span = stops[i].pos - stops[i - 1].pos;
      return lerpColor(stops[i - 1].color, stops[i].color, span > 0 ? (t - stops[i - 1].pos) / span : 1.0f);
    }
  }
  return stops.back().color;
}

struct GradientLine {
  ImVec2 start;
  ImVec2 dir;
  float length;
  float at(ImVec2 p) const { return ((p.x - start.x) * dir.x + (p.y - start.y) * dir.y) / length; }
};

// CSS linear-gradient geometry: the gradient line passes through the box centre
// at `angle`, long enough that the corners land exactly on 0% and 100%.
GradientLine cssLine(ImVec2 min, ImVec2 max, float angleDeg) {
  const float a = angleDeg * IM_PI / 180.0f;
  const ImVec2 dir(std::sin(a), -std::cos(a));
  const float w = max.x - min.x, h = max.y - min.y;
  const float len = std::max(1e-3f, std::fabs(w * dir.x) + std::fabs(h * dir.y));
  const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
  return {ImVec2(c.x - dir.x * len * 0.5f, c.y - dir.y * len * 0.5f), dir, len};
}

// Clips a convex polygon to t >= lo (keepAbove) or t <= hi.
void clipPoly(std::vector<ImVec2>& poly, const GradientLine& line, float bound, bool keepAbove) {
  std::vector<ImVec2> out;
  out.reserve(poly.size() + 2);
  for (size_t i = 0; i < poly.size(); ++i) {
    const ImVec2 p = poly[i];
    const ImVec2 q = poly[(i + 1) % poly.size()];
    const float tp = line.at(p) - bound, tq = line.at(q) - bound;
    const bool pin = keepAbove ? tp >= 0 : tp <= 0;
    const bool qin = keepAbove ? tq >= 0 : tq <= 0;
    if (pin) out.push_back(p);
    if (pin != qin) {
      const float s = tp / (tp - tq);
      out.emplace_back(p.x + (q.x - p.x) * s, p.y + (q.y - p.y) * s);
    }
  }
  poly.swap(out);
}

void fanWithColors(ImDrawList* dl, const std::vector<ImVec2>& poly, const GradientLine& line,
                   std::span<const GradientStop> stops) {
  if (poly.size() < 3) return;
  const int n = static_cast<int>(poly.size());
  dl->PrimReserve((n - 2) * 3, n);
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  const ImDrawIdx base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
  for (const ImVec2& p : poly) dl->PrimWriteVtx(p, uv, colorAt(stops, line.at(p)));
  for (int i = 2; i < n; ++i) {
    dl->PrimWriteIdx(base);
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i - 1));
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i));
  }
}

double normalCdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }

}  // namespace

ImU32 hex(std::string_view s) {
  if (!s.empty() && s[0] == '#') s.remove_prefix(1);
  int v[8] = {};
  for (size_t i = 0; i < s.size() && i < 8; ++i) {
    v[i] = hexDigit(s[i]);
    if (v[i] < 0) return IM_COL32(255, 0, 255, 255);
  }
  switch (s.size()) {
    case 3:
      return IM_COL32(v[0] * 17, v[1] * 17, v[2] * 17, 255);
    case 4:
      return IM_COL32(v[0] * 17, v[1] * 17, v[2] * 17, v[3] * 17);
    case 6:
      return IM_COL32(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5], 255);
    case 8:
      return IM_COL32(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5], v[6] * 16 + v[7]);
    default:
      return IM_COL32(255, 0, 255, 255);
  }
}

ImU32 mix(ImU32 a, ImU32 b, float t) { return lerpColor(b, a, t); }

ImU32 withAlpha(ImU32 c, float alpha) {
  const float a = static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f);
  return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::lround(a)) << IM_COL32_A_SHIFT);
}

ImU32 setAlpha(ImU32 c, float alpha) {
  return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)) << IM_COL32_A_SHIFT);
}

std::string toHex(ImU32 c) {
  char buf[8];
  std::snprintf(buf, sizeof buf, "#%02x%02x%02x", (c >> IM_COL32_R_SHIFT) & 0xFF, (c >> IM_COL32_G_SHIFT) & 0xFF,
                (c >> IM_COL32_B_SHIFT) & 0xFF);
  return buf;
}

void drawLinearGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float angleDeg, std::span<const GradientStop> stops) {
  if (stops.empty() || max.x <= min.x || max.y <= min.y) return;
  const GradientLine line = cssLine(min, max, angleDeg);
  // Band edges are interior seams: anti-aliasing fringes there would show as lines.
  const ImDrawFlags saved = dl->Flags;
  dl->Flags &= ~ImDrawFlags_AAFill;
  std::vector<float> edges;
  edges.push_back(-1e9f);
  for (const auto& s : stops) edges.push_back(s.pos);
  edges.push_back(1e9f);
  for (size_t i = 0; i + 1 < edges.size(); ++i) {
    if (edges[i + 1] <= edges[i]) continue;
    std::vector<ImVec2> poly = {min, ImVec2(max.x, min.y), max, ImVec2(min.x, max.y)};
    clipPoly(poly, line, edges[i], true);
    if (poly.size() >= 3) clipPoly(poly, line, edges[i + 1], false);
    fanWithColors(dl, poly, line, stops);
  }
  dl->Flags = saved;
}

void drawRadialGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, ImVec2 centerFrac, std::span<const GradientStop> stops) {
  if (stops.empty() || max.x <= min.x || max.y <= min.y) return;
  const ImVec2 c(min.x + (max.x - min.x) * centerFrac.x, min.y + (max.y - min.y) * centerFrac.y);
  // farthest-corner sizing for `circle`.
  float r = 0;
  for (ImVec2 k : {min, max, ImVec2(min.x, max.y), ImVec2(max.x, min.y)})
    r = std::max(r, std::sqrt((k.x - c.x) * (k.x - c.x) + (k.y - c.y) * (k.y - c.y)));
  dl->PushClipRect(min, max, true);
  dl->AddRectFilled(min, max, stops.back().color);
  const ImDrawFlags saved = dl->Flags;
  dl->Flags &= ~ImDrawFlags_AAFill;
  constexpr int kSegments = 96;
  constexpr int kRings = 48;
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  // Centre fan, then rings out to the last stop.
  const float lastPos = std::min(1.0f, stops.back().pos);
  dl->PrimReserve(kSegments * 3 + kRings * kSegments * 6, 1 + (kRings + 1) * kSegments);
  const ImDrawIdx base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
  dl->PrimWriteVtx(c, uv, colorAt(stops, 0));
  for (int ring = 0; ring <= kRings; ++ring) {
    const float t = lastPos * static_cast<float>(ring + 1) / static_cast<float>(kRings + 1);
    const ImU32 col = colorAt(stops, t);
    for (int s = 0; s < kSegments; ++s) {
      const float a = 2.0f * IM_PI * static_cast<float>(s) / kSegments;
      dl->PrimWriteVtx(ImVec2(c.x + std::cos(a) * r * t, c.y + std::sin(a) * r * t), uv, col);
    }
  }
  for (int s = 0; s < kSegments; ++s) {
    dl->PrimWriteIdx(base);
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + s));
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + (s + 1) % kSegments));
  }
  for (int ring = 0; ring < kRings; ++ring) {
    const int inner = 1 + ring * kSegments, outer = 1 + (ring + 1) * kSegments;
    for (int s = 0; s < kSegments; ++s) {
      const int s2 = (s + 1) % kSegments;
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + inner + s));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + outer + s));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + outer + s2));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + inner + s));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + outer + s2));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + inner + s2));
    }
  }
  dl->Flags = saved;
  dl->PopClipRect();
}

void drawBackground(ImDrawList* dl, ImVec2 min, ImVec2 max, const Background& bg) {
  if (bg.type == GradientType::Radial)
    drawRadialGradient(dl, min, max, bg.center, bg.stops);
  else
    drawLinearGradient(dl, min, max, bg.angleDeg, bg.stops);
}

void fillRoundedGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float angleDeg, ImU32 from, ImU32 to,
                         ImDrawFlags flags) {
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRectFilled(min, max, IM_COL32_WHITE, rounding, flags);
  const GradientLine line = cssLine(min, max, angleDeg);
  // Interpolate all four channels (so translucent stops stay translucent) and
  // multiply by the shape's own alpha, which is 0 on the anti-aliased fringe.
  const float invLen = line.length > 0.0f ? 1.0f / line.length : 0.0f;
  auto ch = [](ImU32 c, int shift) { return static_cast<float>((c >> shift) & 0xFF); };
  const float fr = ch(from, IM_COL32_R_SHIFT), fg = ch(from, IM_COL32_G_SHIFT), fb = ch(from, IM_COL32_B_SHIFT),
              fa = ch(from, IM_COL32_A_SHIFT);
  const float dr = ch(to, IM_COL32_R_SHIFT) - fr, dg = ch(to, IM_COL32_G_SHIFT) - fg, db = ch(to, IM_COL32_B_SHIFT) - fb,
              da = ch(to, IM_COL32_A_SHIFT) - fa;
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float k = std::clamp(((v.pos.x - line.start.x) * line.dir.x + (v.pos.y - line.start.y) * line.dir.y) * invLen, 0.0f, 1.0f);
    const float shape = ch(v.col, IM_COL32_A_SHIFT) / 255.0f;
    v.col = IM_COL32(static_cast<int>(fr + dr * k + 0.5f), static_cast<int>(fg + dg * k + 0.5f), static_cast<int>(fb + db * k + 0.5f),
                     static_cast<int>((fa + da * k) * shape + 0.5f));
  }
}

void drawShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, const Shadow& shadow) {
  const float alpha = static_cast<float>((shadow.color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  if (shadow.blur <= 0.0f || alpha <= 0.0f) return;
  // Blurring a box edge with a Gaussian (sigma = blur / 2) leaves 1 - Phi(d / sigma)
  // of the colour at distance d outside the edge. The falloff is modelled as
  // `layers` stacked rounded rectangles, each a little larger (expanding a rounded
  // rectangle by e gives the rounded rectangle with radius + e), composited with
  // ordinary alpha blending. Every layer edge is an offset of the base shape, so
  // the result depends only on the distance d from the base shape: it is drawn as
  // one mesh of `rings` offset contours with that composite alpha per contour,
  // interpolated in between (a fan fills the inside). Same look as drawing the
  // layers, a quarter of the vertices, a tenth of the overdraw.
  const double sigma = shadow.blur / 2.0;
  const int layers = std::clamp(static_cast<int>(shadow.blur), 3, 12);
  const double extent = sigma * 2.5;
  const double step = extent / layers;
  min.y += shadow.offsetY;
  max.y += shadow.offsetY;
  if (max.x <= min.x || max.y <= min.y) return;
  float layerAlpha[12], layerEdge[12];
  for (int k = 0; k < layers; ++k) {
    const double w = normalCdf((k + 1) * step / sigma) - normalCdf(k * step / sigma);
    layerAlpha[k] = std::round(std::clamp(alpha * static_cast<float>(w), 0.0f, 1.0f) * 255.0f) / 255.0f;  // as setAlpha()
    layerEdge[k] = static_cast<float>((k + 0.5) * step);
  }
  // Composite alpha at distance d (layer edges anti-aliased over one step).
  auto alphaAt = [&](float d) {
    float keep = 1.0f;
    for (int k = 0; k < layers; ++k)
      keep *= 1.0f - layerAlpha[k] * std::clamp((layerEdge[k] - d) / static_cast<float>(step) + 0.5f, 0.0f, 1.0f);
    return 1.0f - keep;
  };
  // Base radius as ImGui clamps it (PathRect: at most half the shorter side - 1).
  float r0 = std::clamp(rounding, 0.0f, std::max(0.0f, std::min(max.x - min.x, max.y - min.y) * 0.5f - 1.0f));
  if (r0 < 0.5f) r0 = 0.0f;
  const float outer = static_cast<float>(extent);
  // Linear interpolation between contours ~9pt apart stays within ~1/255 of the
  // falloff curve (its curvature is at most 0.24 / sigma^2); corners are
  // tessellated to within ~0.5pt, where the shadow is faint and soft anyway.
  const int rings = std::clamp(static_cast<int>(std::ceil(outer / 9.0f)) + 1, 3, 6);
  const int seg = std::clamp(static_cast<int>(std::ceil((r0 + outer) / 9.0f)) + 1, 2, 7);  // per corner
  const int per = 4 * (seg + 1);
  // Corner centres and directions, clockwise from the top-left corner (y down).
  ImVec2 dir[4 * 8];
  ImVec2 ctr[4 * 8];
  const ImVec2 centres[4] = {ImVec2(min.x + r0, min.y + r0), ImVec2(max.x - r0, min.y + r0), ImVec2(max.x - r0, max.y - r0),
                             ImVec2(min.x + r0, max.y - r0)};
  for (int c = 0; c < 4; ++c)
    for (int i = 0; i <= seg; ++i) {
      const float a = IM_PI * (1.0f + 0.5f * static_cast<float>(c) + 0.5f * static_cast<float>(i) / static_cast<float>(seg));
      dir[c * (seg + 1) + i] = ImVec2(std::cos(a), std::sin(a));
      ctr[c * (seg + 1) + i] = centres[c];
    }
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  dl->PrimReserve(3 * (per - 2) + 6 * per * (rings - 1), per * rings);
  const unsigned base = dl->_VtxCurrentIdx;
  for (int j = 0; j < rings; ++j) {
    const float d = outer * static_cast<float>(j) / static_cast<float>(rings - 1);
    const ImU32 col = setAlpha(shadow.color, j == rings - 1 ? 0.0f : alphaAt(d));
    const float rad = r0 + d;
    for (int i = 0; i < per; ++i) dl->PrimWriteVtx(ImVec2(ctr[i].x + dir[i].x * rad, ctr[i].y + dir[i].y * rad), uv, col);
  }
  for (int i = 1; i + 1 < per; ++i) {
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base));
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i));
    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i + 1));
  }
  for (int j = 0; j + 1 < rings; ++j) {
    const unsigned in = base + static_cast<unsigned>(j * per), out = in + static_cast<unsigned>(per);
    for (int i = 0; i < per; ++i) {
      const unsigned i2 = static_cast<unsigned>((i + 1) % per);
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(in + i));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(out + i));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(out + i2));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(in + i));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(out + i2));
      dl->PrimWriteIdx(static_cast<ImDrawIdx>(in + i2));
    }
  }
}

void drawTextWithShadow(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, std::string_view text,
                        const Shadow& shadow) {
  if (shadow.color != 0) {
    const float a = static_cast<float>((shadow.color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    struct Tap {
      float dx, dy, w;
    };
    // A 3px blur spread over a few taps around the offset.
    static constexpr Tap kTaps[] = {{0, 0, 0.34f}, {-1, 0, 0.12f}, {1, 0, 0.12f}, {0, -1, 0.1f}, {0, 1, 0.14f}, {0, 2, 0.06f}};
    for (const Tap& t : kTaps)
      addTextCrisp(dl, font, size, ImVec2(pos.x + t.dx, pos.y + shadow.offsetY + t.dy), setAlpha(shadow.color, a * t.w), text);
  }
  addTextCrisp(dl, font, size, pos, color, text);
}

void rotateVertices(ImDrawList* dl, int vtxStart, ImVec2 center, float radians) {
  ImGui::ShadeVertsTransformPos(dl, vtxStart, dl->VtxBuffer.Size, center, std::cos(radians), std::sin(radians), center);
}

void scaleVertices(ImDrawList* dl, int vtxStart, ImVec2 origin, ImVec2 scale) {
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) {
    ImVec2& p = dl->VtxBuffer[i].pos;
    p.x = origin.x + (p.x - origin.x) * scale.x;
    p.y = origin.y + (p.y - origin.y) * scale.y;
  }
}

void translateVertices(ImDrawList* dl, int vtxStart, ImVec2 delta) {
  for (int i = vtxStart; i < dl->VtxBuffer.Size; ++i) {
    dl->VtxBuffer[i].pos.x += delta.x;
    dl->VtxBuffer[i].pos.y += delta.y;
  }
}

}  // namespace shiba::ui
