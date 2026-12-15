// features/settings/themePreviews.ts: small painted "postcards" of each animated
// theme, drawn in the Settings swatch. Each painter draws a representative
// still into an arbitrary w x h box. The canvas version drew once with
// Math.random; here the scatter uses a per-theme seed so the still is stable
// from frame to frame. Emoji actors (no colour-emoji font in the native build)
// are drawn as small vector shapes or the app's own icons.
#include <cmath>
#include <functional>
#include <map>
#include <random>
#include <string>

#include "settings_parts.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::settings {
namespace {

constexpr float kPi = 3.14159265358979f;

struct P {
  ImDrawList* dl;
  float x0, y0, w, h;
  std::mt19937 rng;
  float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
  ImVec2 at(float x, float y) const { return ImVec2(x0 + x, y0 + y); }

  void band(float ya, float yb, ImU32 c0, ImU32 c1) {
    dl->AddRectFilledMultiColor(at(0, ya), at(w, yb), c0, c0, c1, c1);
  }
  void fill(ImU32 c0, ImU32 c1) { band(0, h, c0, c1); }
  void circle(float x, float y, float r, ImU32 c) { dl->AddCircleFilled(at(x, y), r, c, std::max(12, static_cast<int>(r * 2))); }
  void rect(float x, float y, float rw, float rh, ImU32 c) { dl->AddRectFilled(at(x, y), at(x + rw, y + rh), c); }
  void tri(ImVec2 a, ImVec2 b, ImVec2 c, ImU32 col) { dl->AddTriangleFilled(at(a.x, a.y), at(b.x, b.y), at(c.x, c.y), col); }
  void dots(int n, float dw, float dh, float r, ImU32 c) {
    for (int i = 0; i < n; ++i) {
      const float x = rnd() * dw, y = rnd() * dh, rr = rnd() * r + 0.4f;
      circle(x, y, rr, c);
    }
  }
  // ctx.arc pie slice from the centre.
  void pie(float cx, float cy, float r, float a0, float a1, ImU32 c) {
    dl->PathLineTo(at(cx, cy));
    dl->PathArcTo(at(cx, cy), r, a0, a1, 24);
    dl->PathFillConvex(c);
  }
  void ellipse(float cx, float cy, float rx, float ry, ImU32 c) { dl->AddEllipseFilled(at(cx, cy), ImVec2(rx, ry), c); }
  void line(float ax, float ay, float bx, float by, ImU32 c, float th) { dl->AddLine(at(ax, ay), at(bx, by), c, th); }
};

// ---- emoji stand-ins ----

// 👾: a little pixel invader.
void invader(P& p, float cx, float cy, float size, ImU32 col) {
  static const char* rows[] = {"..X.....X..", "...X...X...", "..XXXXXXX..", ".XX.XXX.XX.", "XXXXXXXXXXX", "X.XXXXXXX.X",
                               "X.X.....X.X", "...XX.XX..."};
  const float px = size / 11.0f;
  const float ox = cx - size * 0.5f, oy = cy - px * 4;
  for (int r = 0; r < 8; ++r)
    for (int c = 0; c < 11; ++c)
      if (rows[r][c] == 'X') p.rect(ox + c * px, oy + r * px, px + 0.2f, px + 0.2f, col);
}

// 🐠 / 🐟: body, tail, eye.
void fish(P& p, float cx, float cy, float size, ImU32 body, ImU32 fin) {
  const float rx = size * 0.42f, ry = size * 0.26f;
  p.tri(ImVec2(cx - rx * 0.8f, cy), ImVec2(cx - rx * 1.55f, cy - ry), ImVec2(cx - rx * 1.55f, cy + ry), fin);
  p.ellipse(cx, cy, rx, ry, body);
  p.rect(cx - rx * 0.1f, cy - ry * 0.95f, rx * 0.18f, ry * 1.9f, fin);
  p.circle(cx + rx * 0.5f, cy - ry * 0.2f, ry * 0.22f, IM_COL32(20, 20, 30, 255));
}

void iconAt(P& p, IconId id, float cx, float cy, float size, ImU32 col) {
  drawIcon(p.dl, id, p.at(cx - size * 0.5f, cy - size * 0.5f), size, col);
}

void textAt(P& p, const char* s, float x, float y, float size, int weight, ImU32 col, bool centered) {
  const ImVec2 sz = textSize(s, size, weight);
  ImFont* f = font(weight);
  const float isz = imguiSize(f, size);
  const float tx = centered ? x - sz.x * 0.5f : x;
  addTextCrisp(p.dl, f, isz, p.at(tx, y - isz * 0.5f), col, s);
}

// ---- painters ----

void summer(P& p) {
  const float w = p.w, h = p.h;
  p.band(0, h * 0.45f, hex("#8fd4f5"), hex("#eafaff"));
  p.band(h * 0.45f, h * 0.78f, hex("#67cdf0"), hex("#0a6ba6"));
  p.band(h * 0.78f, h, hex("#e6c983"), hex("#f7e2a6"));
  p.circle(w * 0.78f, h * 0.24f, h * 0.12f, hex("#fff4c2"));
  const float bx = w * 0.3f, by = h * 0.66f, br = h * 0.12f;
  const char* cols[] = {"#ff5a5f", "#ffd23f", "#3ea7ff", "#37d67a", "#ff8f3f", "#a66bff"};
  for (int i = 0; i < 6; ++i) p.pie(bx, by, br, i / 6.0f * 2 * kPi, (i + 1) / 6.0f * 2 * kPi, hex(cols[i]));
}

void spaceinvaders(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#10123a"), hex("#05010f"));
  p.dots(26, w, h, 1.1f, rgba(255, 255, 255, 0.7f));
  const float size = h * 0.22f;
  for (int i = 0; i < 4; ++i) invader(p, w * (0.22f + i * 0.19f), h * 0.4f, size, hex("#b678ff"));
  p.tri(ImVec2(w * 0.5f, h * 0.72f), ImVec2(w * 0.44f, h * 0.86f), ImVec2(w * 0.56f, h * 0.86f), hex("#5eead4"));
  p.rect(w * 0.5f - 1.5f, h * 0.58f, 3, h * 0.12f, hex("#8affc1"));
}

void flappybird(P& p) {
  const float w = p.w, h = p.h;
  p.band(0, h * 0.85f, hex("#4ec0ca"), hex("#7ad0d6"));
  const ImU32 green = hex("#5bbf3a");
  const float pw = w * 0.16f;
  p.rect(w * 0.62f, 0, pw, h * 0.34f, green);
  p.rect(w * 0.62f - 3, h * 0.3f, pw + 6, h * 0.06f, green);
  p.rect(w * 0.62f, h * 0.6f, pw, h * 0.25f, green);
  p.rect(w * 0.62f - 3, h * 0.6f, pw + 6, h * 0.06f, green);
  p.rect(0, h * 0.85f, w, h * 0.15f, hex("#ded894"));
  p.rect(0, h * 0.85f, w, 4, hex("#77c043"));
  const float bx = w * 0.34f, by = h * 0.5f, r = h * 0.13f;
  p.tri(ImVec2(bx - r * 0.6f, by), ImVec2(bx - r * 1.5f, by - r * 0.5f), ImVec2(bx - r * 1.45f, by + r * 0.35f), hex("#e8a72c"));
  p.ellipse(bx, by, r * 1.12f, r, hex("#ffd23f"));
  p.ellipse(bx - r * 0.4f, by + r * 0.1f, r * 0.6f, r * 0.36f, hex("#f0a92b"));
  p.circle(bx + r * 0.5f, by - r * 0.3f, r * 0.33f, IM_COL32_WHITE);
  p.circle(bx + r * 0.62f, by - r * 0.3f, r * 0.15f, hex("#20242b"));
  p.tri(ImVec2(bx + r * 0.86f, by - r * 0.06f), ImVec2(bx + r * 1.6f, by + r * 0.12f), ImVec2(bx + r * 0.86f, by + r * 0.34f),
        hex("#f4762a"));
}

void pacman(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#171f57"), hex("#05010f"));
  for (float x = w * 0.12f; x < w; x += w * 0.13f) p.circle(x, h * 0.5f, 2, hex("#ffd98a"));
  p.pie(w * 0.3f, h * 0.5f, h * 0.16f, 0.35f, 2 * kPi - 0.35f, hex("#ffe11a"));
  const float gx = w * 0.68f, gy = h * 0.5f, r = h * 0.15f;
  p.dl->PathArcTo(p.at(gx, gy), r, kPi, 2 * kPi, 16);
  p.dl->PathLineTo(p.at(gx + r, gy + r));
  p.dl->PathLineTo(p.at(gx - r, gy + r));
  p.dl->PathFillConvex(hex("#ff5252"));
  p.circle(gx - r * 0.35f, gy - r * 0.1f, r * 0.3f, IM_COL32_WHITE);
  p.circle(gx + r * 0.35f, gy - r * 0.1f, r * 0.3f, IM_COL32_WHITE);
}

void platformer(P& p) {
  const float w = p.w, h = p.h;
  p.band(0, h, hex("#7ec0ff"), hex("#d7f3b0"));
  p.circle(w * 0.72f, h * 0.24f, h * 0.07f, rgba(255, 255, 255, 0.85f));
  p.circle(w * 0.8f, h * 0.26f, h * 0.05f, rgba(255, 255, 255, 0.85f));
  const float gy = h * 0.72f;
  p.rect(0, gy, w * 0.45f, 8, hex("#6ab04c"));
  p.rect(w * 0.62f, gy, w * 0.38f, 8, hex("#6ab04c"));
  p.rect(0, gy + 8, w * 0.45f, h - gy, hex("#8d5a2b"));
  p.rect(w * 0.62f, gy + 8, w * 0.38f, h - gy, hex("#8d5a2b"));
  p.circle(w * 0.72f, gy - h * 0.16f, h * 0.06f, hex("#ffd54a"));
  const float hx = w * 0.24f, hy = gy - h * 0.26f;
  p.rect(hx - 7, hy, 14, 5, hex("#e94f4f"));
  p.rect(hx - 6, hy + 5, 12, 8, hex("#ffd9b0"));
  p.rect(hx - 6, hy + 13, 12, h * 0.13f, hex("#2f6fed"));
}

void underwater(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#0a4d78"), hex("#021a2e"));
  for (float bx : {w * 0.15f, w * 0.85f}) {
    p.dl->PathLineTo(p.at(bx, h));
    for (float y = h; y > h * 0.5f; y -= 8) p.dl->PathLineTo(p.at(bx + std::sin(y) * 5, y));
    p.dl->PathStroke(hex("#1c7a4a"), 3.0f);
  }
  p.dots(14, w, h, 2, rgba(200, 240, 255, 0.5f));
  fish(p, w * 0.45f, h * 0.45f, h * 0.24f, hex("#ffb547"), hex("#3aa0ff"));
}

void aquarium(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#1a86c4"), hex("#0a4a78"));
  p.rect(0, h * 0.86f, w, h * 0.14f, hex("#e6c983"));
  p.dots(12, w, h * 0.8f, 1.8f, rgba(220, 245, 255, 0.55f));
  fish(p, w * 0.3f, h * 0.4f, h * 0.2f, hex("#ffb547"), hex("#3aa0ff"));
  fish(p, w * 0.66f, h * 0.58f, h * 0.18f, hex("#7fb2d9"), hex("#4f86b3"));
}

void forest(P& p) {
  const float w = p.w, h = p.h;
  p.band(0, h, hex("#bfe6c0"), hex("#3d7a4a"));
  const float treeY = h * 0.9f;
  for (float tx : {w * 0.22f, w * 0.5f, w * 0.78f}) {
    const float tw = w * 0.16f, th = h * 0.6f;
    p.tri(ImVec2(tx, treeY - th), ImVec2(tx - tw / 2, treeY), ImVec2(tx + tw / 2, treeY), hex("#2f6b3c"));
  }
  p.rect(0, treeY, w, h - treeY, rgba(20, 60, 30, 0.4f));
}

void sakura(P& p) {
  const float w = p.w, h = p.h;
  p.band(0, h, hex("#ffd9ec"), hex("#ffeef6"));
  p.dl->AddBezierQuadratic(p.at(0, h * 0.2f), p.at(w * 0.4f, h * 0.1f), p.at(w, h * 0.28f), hex("#7a4a3a"), 3.0f);
  for (int i = 0; i < 10; ++i) {
    const float x = p.rnd() * w, y = p.rnd() * h;
    iconAt(p, IconId::SakuraFlower, x, y, h * 0.12f, hex("#ff9cc8"));
  }
}

void snow(P& p) {
  const float w = p.w, h = p.h;
  // The scene's night sky (#1b2846 -> #41608f) with a pale snowfield.
  p.band(0, h, hex("#142039"), hex("#2f4a78"));
  p.rect(0, h * 0.82f, w, h * 0.18f, hex("#c9d8ef"));
  p.dots(30, w, h * 0.85f, 2, rgba(255, 255, 255, 0.9f));
  iconAt(p, IconId::Snowflake, w * 0.5f, h * 0.4f, h * 0.3f, hex("#a9cdf5"));
}

void blizzard(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#2a4168"), hex("#0d1a33"));  // the scene's storm sky (#0a1730 / #33517f)
  for (int i = 0; i < 30; ++i) {
    const float x = p.rnd() * w, y = p.rnd() * h;
    p.line(x, y, x - 6, y + 10, rgba(255, 255, 255, 0.75f), 1.4f);
  }
}

void hacker(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#020a02"), IM_COL32_BLACK);
  // The katakana of the canvas version need a CJK face; digits and symbols carry the look.
  const char* chars[] = {"0", "1", "ｱ", "ｲ", "ｳ", "ｴ", "ｵ", "<", ">", "#", "$"};
  const float size = std::round(h * 0.16f);
  for (int col = 0; col < 8; ++col) {
    const float x = (col + 0.5f) * (w / 8);
    for (int row = 0; row < 5; ++row) {
      const float y = (row + 0.5f) * (h / 5);
      const float a = 0.25f + p.rnd() * 0.7f;
      const char* ch = chars[static_cast<int>(p.rnd() * 11) % 11];
      textAt(p, ch, x, y, size, 400, rgba(80, 255, 120, a), true);
    }
  }
}

// hsl(h, 85%, 65%) -> rgb
ImU32 hsl(float hue, float s, float l) {
  auto f = [&](float n) {
    const float k = std::fmod(n + hue / 30.0f, 12.0f);
    const float a = s * std::min(l, 1 - l);
    return l - a * std::max(-1.0f, std::min({k - 3, 9 - k, 1.0f}));
  };
  return IM_COL32(static_cast<int>(f(0) * 255), static_cast<int>(f(8) * 255), static_cast<int>(f(4) * 255), 255);
}

void antigravity(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#150f36"), hex("#4c1d95"));
  const float g = std::max(10.0f, h / 6);
  for (float y = g / 2; y < h; y += g)
    for (float x = g / 2; x < w; x += g) p.circle(x, y, 2.2f, hsl(std::fmod((x / w + y / h) * 300.0f, 360.0f), 0.85f, 0.65f));
}

void doge(P& p) {
  const float w = p.w, h = p.h;
  p.fill(hex("#ffe9a8"), hex("#ffc94d"));
  if (auto tex = image(ImageId::Doge)) {
    const float dh = h * 0.62f, dw = dh * tex->size().x / std::max(1.0f, tex->size().y);
    drawImage(p.dl, *tex, p.at(w * 0.62f - dw * 0.5f, h * 0.56f - dh * 0.5f), p.at(w * 0.62f + dw * 0.5f, h * 0.56f + dh * 0.5f),
              ImageFit::Contain);
  }
  const float size = std::round(h * 0.14f);
  textAt(p, "wow", w * 0.08f, h * 0.3f, size, 700, hex("#e05aa0"), false);
  textAt(p, "such theme", w * 0.06f, h * 0.72f, size, 700, hex("#57b04a"), false);
}

void tokyo(P& p) {
  const float w = p.w, h = p.h;
  const float vpX = w * 0.5f, vpY = h * 0.58f;
  p.band(0, vpY, hex("#040917"), hex("#14365f"));
  p.dots(14, w, h * 0.35f, 0.6f, rgba(223, 232, 255, 0.45f));
  const float th = h * 0.62f, base = vpY + h * 0.02f;
  auto halfAt = [&](float t) { return w * 0.09f * std::pow(1 - t / 0.75f, 1.5f); };
  for (int side : {-1, 1}) {
    for (int i = 0; i <= 24; ++i) {
      const float t = (i / 24.0f) * 0.86f;
      const float px = vpX + side * (t >= 0.62f ? w * 0.012f : halfAt(t));
      p.dl->PathLineTo(p.at(px, base - th * t));
    }
    p.dl->PathStroke(hex("#ffb03a"), 1.0f);
  }
  p.line(vpX, base - th * 0.86f, vpX, base - th, hex("#ffb03a"), 1.0f);
  p.rect(vpX - w * 0.045f, base - th * 0.52f, w * 0.09f, h * 0.016f, hex("#ff9a2e"));
  for (int i = 0; i < 5; ++i) {
    const float pp = 1 - i * 0.18f;
    const float bw = w * 0.13f * pp, bh = h * (0.34f - i * 0.05f);
    p.rect(vpX - w * 0.5f * pp - bw * 0.2f, vpY - bh, bw, bh + h * 0.2f, hex("#0d1a35"));
    p.rect(vpX + w * 0.5f * pp - bw * 0.8f, vpY - bh, bw, bh + h * 0.2f, hex("#0d1a35"));
  }
  p.dots(30, w, vpY, 0.5f, rgba(214, 232, 255, 0.7f));
  p.dl->PathLineTo(p.at(vpX - w * 0.02f, vpY));
  p.dl->PathLineTo(p.at(vpX + w * 0.02f, vpY));
  p.dl->PathLineTo(p.at(w * 1.05f, h));
  p.dl->PathLineTo(p.at(-w * 0.05f, h));
  p.dl->PathFillConvex(hex("#0c1226"));
  p.line(w * 0.72f, h, vpX + w * 0.03f, vpY + h * 0.03f, rgba(255, 246, 224, 0.9f), 2.0f);
  p.line(w * 0.2f, h, vpX - w * 0.03f, vpY + h * 0.03f, rgba(255, 90, 70, 0.85f), 2.0f);
  p.circle(w * 0.13f, vpY - h * 0.1f, h * 0.025f, rgba(255, 196, 110, 0.85f));
  p.circle(w * 0.87f, vpY - h * 0.06f, h * 0.02f, rgba(255, 196, 110, 0.85f));
}

using Painter = void (*)(P&);
const std::map<std::string, Painter>& painters() {
  static const std::map<std::string, Painter> m = {
      {"tokyo", tokyo},         {"summer", summer},       {"spaceinvaders", spaceinvaders}, {"flappybird", flappybird},
      {"pacman", pacman},       {"platformer", platformer}, {"underwater", underwater},     {"aquarium", aquarium},
      {"forest", forest},       {"sakura", sakura},       {"snow", snow},                   {"blizzard", blizzard},
      {"hacker", hacker},       {"antigravity", antigravity}, {"doge", doge}};
  return m;
}

}  // namespace

bool hasThemePreview(const std::string& themeId) { return painters().count(themeId) > 0; }

void paintThemePreview(const std::string& themeId, ImDrawList* dl, ImVec2 min, ImVec2 max) {
  auto it = painters().find(themeId);
  if (it == painters().end()) return;
  P p{dl, min.x, min.y, max.x - min.x, max.y - min.y, std::mt19937(static_cast<unsigned>(std::hash<std::string>{}(themeId)))};
  dl->PushClipRect(min, max, true);
  it->second(p);
  dl->PopClipRect();
}

}  // namespace shiba::ui::settings
