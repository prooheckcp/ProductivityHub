// theme/themes/hacker.tsx: matrix rain plus a few terminal commands that type
// themselves out, hold, and fade.
//
// The canvas never clears: each frame washes rgba(2, 6, 4, 0.08) over the last,
// which is what leaves a fading trail behind each falling glyph and, within a
// second, buries the gradient under an almost opaque near-black. ImDrawList has
// no persistent surface, so the port keeps each column's recent glyphs and
// redraws them with the alpha they would have left after `age` washes
// (0.92^age), over a wash layer whose opacity builds up the same way. Canvas
// 8-bit blending stalls the wash at about 97.6% opacity; so does this.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "shiba/ui/theme.hpp"
#include "shiba/ui/theme_scenes.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui {
namespace {

using namespace scene;

constexpr std::string_view GLYPHS = "01$#/\\<>{}[]()+-=*^%!&|;:,.?~ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr float FONT_SIZE = 16;

constexpr std::array<const char*, 18> COMMANDS = {
    "$ git commit -m \"fix bug\"",
    "$ npm run build",
    "$ sudo rm -rf node_modules",
    "$ ls -la",
    "> Compiling...",
    "$ docker ps -a",
    "$ ssh user@10.0.0.1",
    "> Build succeeded \xE2\x9C\x93",
    "$ git push origin main",
    "$ python manage.py runserver",
    "> 200 OK",
    "$ curl -X GET /api/v1/users",
    "$ cd ~/projects/app",
    "$ npm install --save-dev",
    "> Tests passed (42/42)",
    "$ echo $PATH",
    "$ chmod +x deploy.sh",
    "$ kubectl get pods",
};

constexpr float kWash = 0.08f;
constexpr float kWashCap = 0.976f;  // where 8-bit canvas blending stops converging
constexpr int kTrail = 44;          // 0.92^44 < 0.03: older glyphs are invisible

struct Trace {
  float y = -1e9f;
  float brightness = 0;
  char glyph = ' ';
};

struct Column {
  float y, speed, brightness;
  std::array<Trace, kTrail> trail{};  // ring buffer, indexed by frame number
};

enum class Phase { Typing, Holding, Fading };

struct CommandLine {
  std::string text;
  float x, y;
  int revealed = 0;
  float alpha = 0;
  Phase phase = Phase::Typing;
  double holdUntil = 0;
  float charTimer = 0;
};

struct State {
  float width = 0, height = 0;
  std::vector<Column> columns;
  std::vector<float> depth;  // reskin: per-column depth (0.4 far .. 1 near), fixed per index
  std::vector<CommandLine> lines;
  FixedStep step;
  long frame = 0;    // animation frames since mount
  double nowMs = 0;  // performance.now() stand-in
} g;

Column randomColumn() {
  return Column{static_cast<float>(random()) * -100, 0.25f + static_cast<float>(random()) * 0.35f,
                0.5f + static_cast<float>(random()) * 0.5f};
}

CommandLine randomCommand(float width, float height) {
  CommandLine c;
  c.text = COMMANDS[static_cast<size_t>(random() * COMMANDS.size()) % COMMANDS.size()];
  c.x = static_cast<float>(random()) * std::max(0.0f, width - 300);
  c.y = static_cast<float>(random()) * height;
  return c;
}

void resize(float width, float height) {
  g.width = width;
  g.height = height;
  const int count = static_cast<int>(std::ceil(width / FONT_SIZE));
  g.columns.clear();
  for (int i = 0; i < count; ++i) g.columns.push_back(randomColumn());
  g.depth.resize(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) {
    SeededRng rng(0x4ac3u + static_cast<uint32_t>(i) * 7919u);
    const float r = rng.f();
    g.depth[static_cast<size_t>(i)] = r < 0.35f ? 0.4f + r : 1.0f - (r - 0.35f) * 0.25f;
  }
}

// JS string length (UTF-16 units); every glyph here is in the BMP.
int utf16Length(const std::string& text) {
  int n = 0;
  for (unsigned char c : text)
    if ((c & 0xC0) != 0x80) ++n;
  return n;
}

// One requestAnimationFrame of the TS draw(): advance the rain and the typing.
void simulateFrame(float dtMs) {
  g.nowMs += dtMs;
  const long slot = g.frame % kTrail;
  for (Column& column : g.columns) {
    const char glyph = GLYPHS[static_cast<size_t>(random() * GLYPHS.size()) % GLYPHS.size()];
    const float y = column.y * FONT_SIZE;
    column.trail[slot] = Trace{y, column.brightness, glyph};
    column.y += column.speed;
    if (y > g.height && random() > 0.975) {
      auto trail = column.trail;
      column = randomColumn();
      column.trail = trail;  // what was already painted stays on the canvas
    }
  }
  for (CommandLine& line : g.lines) {
    line.charTimer += dtMs;
    if (line.phase == Phase::Typing) {
      line.alpha = std::min(1.0f, line.alpha + dtMs / 400);
      if (line.charTimer > 35) {
        line.charTimer = 0;
        line.revealed += 1;
        if (line.revealed >= utf16Length(line.text)) {
          line.phase = Phase::Holding;
          line.holdUntil = g.nowMs + 2200;
        }
      }
    } else if (line.phase == Phase::Holding) {
      if (g.nowMs > line.holdUntil) line.phase = Phase::Fading;
    } else {
      line.alpha -= dtMs / 900;
      if (line.alpha <= 0) line = randomCommand(g.width, g.height);
    }
  }
  ++g.frame;
}

// text.slice(0, revealed) counts UTF-16 units; the only non-ASCII glyph (the
// check mark) is one unit but three UTF-8 bytes, so keep whole code points.
std::string_view revealedPrefix(const std::string& text, int units) {
  size_t i = 0;
  int n = 0;
  while (i < text.size() && n < units) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    i += c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    ++n;
  }
  return std::string_view(text).substr(0, std::min(i, text.size()));
}

void drawHacker(const SceneFrame& f) {
  const float width = f.max.x - f.min.x, height = f.max.y - f.min.y;
  if (f.restarted) {
    g = State{};
    resize(width, height);
    for (int i = 0; i < 3; ++i) g.lines.push_back(randomCommand(width, height));
  } else if (width != g.width || height != g.height) {
    resize(width, height);
  }
  const int steps = g.step.advance(f.dt);
  for (int i = 0; i < steps; ++i) simulateFrame(1000.0f / 60.0f);

  ImDrawList* dl = f.dl;
  const ImU32 tint = tokens().gradient->contrast;
  // The accumulated wash: 1 - 0.92^frames, capped where canvas rounding stalls.
  const float wash = std::min(kWashCap, 1.0f - std::pow(1.0f - kWash, static_cast<float>(g.frame)));
  dl->AddRectFilled(f.min, f.max, rgbaf(2, 6, 4, wash));

  const SceneFont mono = sceneFont(platform::FontRole::Mono, 400);
  if (mono) {
    ImFont* font = mono.font;
    const float size = mono.imguiSize(FONT_SIZE);
    char buf[2] = {0, 0};
    // Oldest first so newer glyphs paint over the trail, as on the canvas.
    for (int age = kTrail - 1; age >= 0; --age) {
      const long frameNo = g.frame - 1 - age;
      if (frameNo < 0) continue;
      const float fade = std::pow(1.0f - kWash, static_cast<float>(age));
      const long slot = frameNo % kTrail;
      for (size_t i = 0; i < g.columns.size(); ++i) {
        const Trace& t = g.columns[i].trail[slot];
        if (t.y < -FONT_SIZE * 1.5f || t.y > height) continue;
        buf[0] = t.glyph;
        const float d = g.depth[i];
        dl->AddText(font, size, ImVec2(f.min.x + i * FONT_SIZE, f.min.y + t.y), alphaMul(tint, t.brightness * fade * d), buf, buf + 1);
      }
    }
  }

  // Reskin: a soft bloom on each column's leading glyph (the freshest trace),
  // brighter on near columns.
  if (g.frame > 0) {
    const long slot = (g.frame - 1) % kTrail;
    for (size_t i = 0; i < g.columns.size(); ++i) {
      const Trace& t = g.columns[i].trail[slot];
      if (t.y < -FONT_SIZE || t.y > height) continue;
      const float d = g.depth[i];
      glow(dl, ImVec2(f.min.x + i * FONT_SIZE + FONT_SIZE * 0.3f, f.min.y + t.y + FONT_SIZE * 0.6f), FONT_SIZE * 1.3f,
           alphaMul(tint, 0.20f * t.brightness * d * d));
    }
  }
  // CRT feel: a faint phosphor glow in the middle, edges falling off to black.
  glowEllipse(dl, ImVec2(f.min.x + width * 0.5f, f.min.y + height * 0.45f), width * 0.6f, height * 0.55f, alphaMul(tint, 0.035f));
  vband(dl, f.min.x, f.min.y, f.max.x, f.min.y + height * 0.14f, rgbaf(0, 0, 0, 0.35f), rgbaf(0, 0, 0, 0));
  vband(dl, f.min.x, f.max.y - height * 0.18f, f.max.x, f.max.y, rgbaf(0, 0, 0, 0), rgbaf(0, 0, 0, 0.4f));

  for (const CommandLine& line : g.lines) {
    float a = std::clamp(line.alpha, 0.0f, 1.0f) * 0.55f;
    if (a <= 0 || line.revealed <= 0) continue;
    // Repainted every frame over its own washed copy, the text settles at
    // a / (1 - 0.92 (1 - a)) coverage on the canvas, not at `a`.
    a = a / (kWash + (1.0f - kWash) * a);
    const std::string_view shown = revealedPrefix(line.text, line.revealed);
    drawText(dl, mono, 13, ImVec2(f.min.x + line.x, f.min.y + line.y), alphaMul(tint, a), shown);
    // Blinking block cursor while the line types and holds.
    if (mono && line.phase != Phase::Fading && std::fmod(g.nowMs, 1000.0) < 560.0) {
      const float cx = f.min.x + line.x + mono.width(13, shown) + 2;
      const float cy = f.min.y + line.y + 2;
      dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + 7.5f, cy + 15), alphaMul(tint, a * 0.85f));
    }
  }
}

SHIBA_THEME_SCENE("hacker", drawHacker);

}  // namespace
}  // namespace shiba::ui
