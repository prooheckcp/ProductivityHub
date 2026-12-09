// theme/themes/doge.tsx + the Doge rules of components/DecorationOverlay.css:
// paw prints pulsing in and out, doge-meme phrases in bold Comic Sans that pop
// in, drift up and fade, and the doge itself bobbing in the bottom-right corner.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <stb_image.h>

#include "shiba/ui/draw.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

// Scattered paw prints that gently pulse in and out behind everything.
struct Spot {
  float top, left, size;  // top/left in % of the window
};
constexpr std::array<Spot, 8> SPOTS = {{
    {6, 10, 32},
    {16, 82, 26},
    {48, 4, 30},
    {72, 90, 36},
    {84, 20, 24},
    {38, 95, 22},
    {60, 46, 20},
    {12, 55, 18},
}};

// Classic doge-meme grammar: "such X", "much Y", "very Z", "so W", "wow".
constexpr std::array<const char*, 18> PHRASES = {
    "wow",          "such app",   "much tracking", "very productive", "so code",       "much focus",
    "many hours",   "such wow",   "very timer",    "much achievement", "so stats",     "very coding",
    "much streak",  "such grind", "many commits",  "very focus",       "so productive", "wow much work",
};

// The meme's signature multi-colour Comic Sans — bright, saturated hues chosen
// to pop against the gold/amber gradient (yellow would vanish, so it's out).
constexpr std::array<const char*, 7> COLORS = {
    "#e11d48",  // rose red
    "#2563eb",  // royal blue
    "#16a34a",  // green
    "#db2777",  // magenta
    "#7c3aed",  // purple
    "#0891b2",  // teal
    "#c2410c",  // burnt orange
};

// Matches the .decoration-overlay__doge-text animation duration.
constexpr double PHRASE_LIFETIME = 3.6;

struct Phrase {
  std::string text;
  ImU32 color;
  float top, left, size, rotate;  // top/left in %, rotate in degrees
  double born;
};

struct State {
  std::vector<Phrase> phrases;
  double nextSpawn = 0.4;  // a short lead-in before the first "wow"
  // Blurred silhouette of doge.png for `filter: drop-shadow(0 8px 16px ...)`.
  std::shared_ptr<Texture> shadow;
  float shadowPad = 0;    // padding around the image, in texture pixels
  float shadowScale = 1;  // texture pixels per source-image pixel
  bool shadowTried = false;
} g;

template <size_t N>
const char* pickStr(const std::array<const char*, N>& arr) {
  return arr[static_cast<size_t>(random() * N) % N];
}

void spawn(double now) {
  Phrase p;
  p.text = pickStr(PHRASES);
  p.color = ui::hex(pickStr(COLORS));
  // keep clear of the very edges so wide phrases stay on screen
  p.top = 8 + static_cast<float>(random()) * 74;
  p.left = 6 + static_cast<float>(random()) * 68;
  p.size = 26 + static_cast<float>(random()) * 26;
  p.rotate = -12 + static_cast<float>(random()) * 24;
  p.born = now;
  g.phrases.push_back(std::move(p));
  // stagger the next spawn so the screen never feels metronomic
  g.nextSpawn = now + 0.7 + random() * 1.1;
}

// Three box-blur passes over an alpha channel (about a Gaussian of `sigma`).
void blurAlpha(std::vector<float>& a, int w, int h, float sigma) {
  const int r = std::max(1, static_cast<int>(std::round(sigma * 0.85f)));
  std::vector<float> tmp(a.size());
  for (int pass = 0; pass < 3; ++pass) {
    for (int y = 0; y < h; ++y) {
      float acc = 0;
      for (int x = -r; x <= r; ++x) acc += a[y * w + std::clamp(x, 0, w - 1)];
      for (int x = 0; x < w; ++x) {
        tmp[y * w + x] = acc / (2 * r + 1);
        acc += a[y * w + std::min(x + r + 1, w - 1)] - a[y * w + std::max(x - r, 0)];
      }
    }
    for (int x = 0; x < w; ++x) {
      float acc = 0;
      for (int y = -r; y <= r; ++y) acc += tmp[std::clamp(y, 0, h - 1) * w + x];
      for (int y = 0; y < h; ++y) {
        a[y * w + x] = acc / (2 * r + 1);
        acc += tmp[std::min(y + r + 1, h - 1) * w + x] - tmp[std::max(y - r, 0) * w + x];
      }
    }
  }
}

// Builds the drop-shadow texture once: the image's alpha, downscaled, padded and
// blurred, as white so the draw tint gives the shadow colour.
void buildShadow(float displayWidth) {
  g.shadowTried = true;
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load((assetsDir() + "/images/doge.png").c_str(), &w, &h, &n, 4);
  if (px == nullptr) return;
  constexpr float kDown = 0.25f;
  const int sw = std::max(1, static_cast<int>(w * kDown)), sh = std::max(1, static_cast<int>(h * kDown));
  // CSS blur radius 16px is a Gaussian with sigma 8px at the displayed size.
  const float sigma = 8.0f * (w / displayWidth) * kDown;
  const int pad = static_cast<int>(std::ceil(sigma * 3));
  const int tw = sw + 2 * pad, th = sh + 2 * pad;
  std::vector<float> alpha(static_cast<size_t>(tw) * th, 0.0f);
  for (int y = 0; y < sh; ++y)
    for (int x = 0; x < sw; ++x) {
      // box-filter the source block
      float acc = 0;
      int cnt = 0;
      const int x0 = static_cast<int>(x / kDown), y0 = static_cast<int>(y / kDown);
      for (int yy = y0; yy < std::min(h, y0 + 4); ++yy)
        for (int xx = x0; xx < std::min(w, x0 + 4); ++xx) {
          acc += px[(static_cast<size_t>(yy) * w + xx) * 4 + 3] / 255.0f;
          ++cnt;
        }
      alpha[static_cast<size_t>(y + pad) * tw + x + pad] = cnt ? acc / cnt : 0.0f;
    }
  stbi_image_free(px);
  blurAlpha(alpha, tw, th, sigma);
  std::vector<unsigned char> rgba(static_cast<size_t>(tw) * th * 4, 255);
  for (size_t i = 0; i < alpha.size(); ++i) rgba[i * 4 + 3] = static_cast<unsigned char>(std::clamp(alpha[i], 0.0f, 1.0f) * 255.0f + 0.5f);
  g.shadow = Texture::fromRGBA(tw, th, rgba.data());
  g.shadowPad = static_cast<float>(pad);
  g.shadowScale = kDown;
}

void drawDoge(const SceneFrame& f) {
  if (f.restarted) {
    g.phrases.clear();
    g.nextSpawn = 0.4;
  }
  const double now = f.time;
  const float W = f.max.x - f.min.x, H = f.max.y - f.min.y;
  ImDrawList* dl = f.dl;

  // ---- paws: .decoration-overlay__item--fade in the theme's contrast colour ----
  const ImU32 tint = tokens().gradient->contrast;
  for (size_t i = 0; i < SPOTS.size(); ++i) {
    const Spot& s = SPOTS[i];
    const float delay = std::fmod(static_cast<float>(i) * 1.3f, 6.0f);
    float opacity = 0.22f, scale = 1.0f;  // .decoration-overlay__item before its delay elapses
    if (now >= delay) {
      const float p = loopProgress(now, 6.0f, delay);
      opacity = keyframes({{0, 0}, {0.5f, 0.24f}, {1, 0}}, p, easeInOut);
      scale = keyframes({{0, 0.85f}, {0.5f, 1.0f}, {1, 0.85f}}, p, easeInOut);
    }
    if (opacity <= 0.002f) continue;
    const ImVec2 pos(f.min.x + W * s.left / 100.0f, f.min.y + H * s.top / 100.0f);
    const int start = dl->VtxBuffer.Size;
    drawIcon(dl, IconId::Paw, pos, s.size, tint);
    scaleVertices(dl, start, ImVec2(pos.x + s.size / 2, pos.y + s.size / 2), ImVec2(scale, scale));
    multiplyAlpha(dl, start, opacity);
  }

  // ---- warm bokeh (reskin): soft sparkles drifting up at two depths, far ones
  // slower and dimmer (parallax). Glow sprites, one quad each. ----
  for (int i = 0; i < 12; ++i) {
    const float depth = (i % 3 == 0) ? 1.0f : 0.45f;
    const float speed = 6.0f + 10.0f * depth;
    const float seedX = std::fmod(i * 0.618034f, 1.0f), seedP = std::fmod(i * 0.414214f, 1.0f);
    const float y = std::fmod(seedP * (H + 80) - static_cast<float>(now) * speed, H + 80);
    const float yy = y < 0 ? y + H + 80 : y;
    const float x = W * seedX + std::sin(static_cast<float>(now) * 0.3f + i) * 18 * depth;
    const float tw = 0.6f + 0.4f * std::sin(static_cast<float>(now) * 0.8f + i * 1.7f);
    glow(dl, ImVec2(f.min.x + x, f.min.y + yy - 40), (10 + 14 * depth), rgbaf(255, 246, 214, (0.10f + 0.14f * depth) * tw));
  }

  // ---- phrases ----
  if (f.dt > 0 || f.restarted) {
    while (now >= g.nextSpawn) spawn(g.nextSpawn);
    std::erase_if(g.phrases, [&](const Phrase& p) { return now - p.born >= PHRASE_LIFETIME; });
  }
  const SceneFont comic = sceneFont(platform::FontRole::Comic, 700);
  for (const Phrase& p : g.phrases) {
    const float t = static_cast<float>((now - p.born) / PHRASE_LIFETIME);
    const float opacity = keyframes({{0, 0}, {0.18f, 0.95f}, {0.75f, 0.9f}, {1, 0}}, t, easeOut);
    const float ty = keyframes({{0, 10}, {0.18f, 0}, {0.3f, -2}, {0.75f, -16}, {1, -34}}, t, easeOut);
    const float sc = keyframes({{0, 0.6f}, {0.18f, 1.05f}, {0.3f, 1}, {0.75f, 1}, {1, 0.95f}}, t, easeOut);
    if (opacity <= 0.002f || !comic) continue;
    constexpr float kLetter = 0.5f;
    const float textW = comic.width(p.size, p.text, kLetter);
    const float lineH = p.size * 1.5f;  // body line-height: 1.5
    const ImVec2 box(f.min.x + W * p.left / 100.0f, f.min.y + H * p.top / 100.0f);
    const ImVec2 textPos(box.x, box.y + (lineH - comic.imguiSize(p.size)) * 0.5f);
    const ImVec2 origin(box.x + textW * 0.5f, box.y + lineH * 0.5f);
    const int start = dl->VtxBuffer.Size;
    // text-shadow: 0 1px 2px rgba(255,255,255,.7). Reskin: a soft white halo
    // sprite behind the phrase plus one offset copy, instead of five blurred
    // text passes: softer, and two text draws instead of six.
    glowEllipse(dl, origin, textW * 0.62f + p.size * 0.6f, lineH * 0.85f, rgbaf(255, 255, 255, 0.34f * opacity));
    drawText(dl, comic, p.size, ImVec2(textPos.x, textPos.y + 1), rgbaf(255, 255, 255, 0.55f * opacity), p.text, kLetter);
    drawText(dl, comic, p.size, textPos, alphaMul(p.color, opacity), p.text, kLetter);
    // transform: translateY(ty) scale(sc) rotate(r) about the box centre
    Xform xf;
    xf.translate(origin.x, origin.y + ty);
    xf.scaleBy(sc, sc);
    xf.rotate(p.rotate * kPi / 180.0f);
    xf.translate(-origin.x, -origin.y);
    transformVertices(dl, start, xf);
  }

  // ---- the doge, parked bottom-right, gently bobbing ----
  std::shared_ptr<Texture> img = image(ImageId::Doge);
  if (img) {
    const ImVec2 isz = img->size();
    const float w = std::clamp(W * 0.18f, 140.0f, 240.0f);  // clamp(140px, 18vw, 240px)
    const float h = isz.x > 0 ? w * isz.y / isz.x : w;
    const float right = W * 0.02f, bottom = -H * 0.02f;
    const ImVec2 mn(f.min.x + W - right - w, f.min.y + H - bottom - h);
    const ImVec2 mx(mn.x + w, mn.y + h);
    const float p = loopProgress(now, 3.4f);
    const float by = keyframes({{0, 0}, {0.5f, -12}, {1, 0}}, p, easeInOut);
    const float rot = keyframes({{0, -1.5f}, {0.5f, 1.5f}, {1, -1.5f}}, p, easeInOut) * kPi / 180.0f;
    const ImVec2 pivot(mn.x + w * 0.5f, mx.y);  // transform-origin: bottom center
    Xform xf;
    xf.translate(pivot.x, pivot.y + by);
    xf.rotate(rot);
    xf.translate(-pivot.x, -pivot.y);
    constexpr float kOpacity = 0.9f;
    // Warm sunlit halo behind the doge and a soft contact shadow on the ground
    // (outside the bob transform: the light and the floor stay put).
    glowEllipse(dl, ImVec2(mn.x + w * 0.5f, mn.y + h * 0.45f), w * 0.95f, h * 0.85f, rgbaf(255, 236, 170, 0.45f));
    glowEllipse(dl, ImVec2(mn.x + w * 0.5f, mx.y - h * 0.03f), w * (0.46f + by * 0.006f), h * 0.07f, rgbaf(74, 46, 0, 0.22f));
    const int start = dl->VtxBuffer.Size;
    if (!g.shadowTried) buildShadow(w);
    if (g.shadow) {
      // drop-shadow(0 8px 16px rgba(74, 46, 0, 0.25)), sized to the image box
      const float k = w / (isz.x * g.shadowScale);  // display px per shadow-texture px
      const float pad = g.shadowPad * k;
      dl->AddImage(g.shadow->ref(), ImVec2(mn.x - pad, mn.y - pad + 8), ImVec2(mx.x + pad, mx.y + pad + 8), ImVec2(0, 0),
                   ImVec2(1, 1), rgbaf(74, 46, 0, 0.25f * kOpacity));
    }
    dl->AddImage(img->ref(), mn, mx, ImVec2(0, 0), ImVec2(1, 1), rgbaf(255, 255, 255, kOpacity));
    transformVertices(dl, start, xf);
  }
}

SHIBA_THEME_SCENE("doge", drawDoge);

}  // namespace
}  // namespace shiba::ui
