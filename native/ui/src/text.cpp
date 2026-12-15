#include "shiba/ui/text.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {
namespace {

ImU32 resolvedColor(const TextStyle& s) {
  const ImU32 c = s.color != 0 ? s.color : tokens().textPrimary;
  return s.opacity < 1.0f ? withAlpha(c, s.opacity) : c;
}

const char* utf8Prev(const char* begin, const char* p) {
  if (p <= begin) return begin;
  --p;
  while (p > begin && (static_cast<unsigned char>(*p) & 0xC0) == 0x80) --p;
  return p;
}

// True when the style needs the glyph-by-glyph path.
bool shaped(const TextStyle& s) { return s.letterSpacing != 0.0f || s.tabular || s.uppercase; }

float digitCell(ImFont* f, float sz) {
  ImFontBaked* baked = f->GetFontBaked(sz);
  if (baked == nullptr) return sz * 0.6f;
  const float scale = baked->Size > 0 ? sz / baked->Size : 1.0f;
  float w = 0;
  for (ImWchar c = '0'; c <= '9'; ++c) w = std::max(w, baked->GetCharAdvance(c) * scale);
  return w;
}

// Lays out [b, e) one glyph at a time with letter-spacing, tabular digits and
// uppercase; draws it when `dl` is set. Returns the advance width (no spacing
// after the last glyph). All text is drawn here, styled or not: each glyph
// lands on a whole device pixel and is drawn at its bake's own size, so the
// atlas texels map 1:1 onto the framebuffer (ImGui's AddText accumulates
// fractional advances and stretches a bake to sizes between whole units, and
// the linear filter then blurs the glyphs). Widths are the same as AddText's.
float runGlyphs(ImDrawList* dl, ImFont* f, float sz, ImVec2 pos, ImU32 col, const char* b, const char* e, const TextStyle& s) {
  ImFontBaked* baked = f->GetFontBaked(sz);
  if (baked == nullptr) return 0.0f;
  const float scale = baked->Size > 0 ? sz / baked->Size : 1.0f;
  const float cell = s.tabular ? digitCell(f, sz) : 0.0f;
  // Glyphs land on device pixels (not whole points), so tracking stays even on Retina.
  const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  ImDrawFlags savedFlags = 0;
  if (dl) {
    savedFlags = dl->Flags;
    dl->Flags |= ImDrawFlags_TextNoPixelSnap;
  }
  const float y = std::floor(pos.y * density) / density;
  float x = 0.0f;
  bool first = true;
  while (b < e) {
    unsigned int c = 0;
    const int n = ImTextCharFromUtf8(&c, b, e);
    b += n > 0 ? n : 1;
    if (c == 0) break;
    if (s.uppercase && c >= 'a' && c <= 'z') c -= 32;
    if (!first) x += s.letterSpacing;
    first = false;
    const float adv = baked->GetCharAdvance(static_cast<ImWchar>(c)) * scale;
    float gx = x, w = adv;
    if (s.tabular && c >= '0' && c <= '9') {
      gx = x + (cell - adv) * 0.5f;
      w = cell;
    }
    if (dl)
      f->RenderChar(dl, baked->Size, ImVec2(std::floor((pos.x + gx) * density + 0.5f) / density, y), col,
                    static_cast<ImWchar>(c));
    x += w;
  }
  if (dl) dl->Flags = savedFlags;
  return x;
}

float lineWidth(ImFont* f, float sz, const char* b, const char* e, const TextStyle& s) {
  if (!shaped(s)) return f->CalcTextSizeA(sz, FLT_MAX, 0.0f, b, e).x;
  return runGlyphs(nullptr, f, sz, ImVec2(0, 0), 0, b, e, s);
}

// One line with the optional --on-bg-text-shadow, plain or shaped.
void drawLine(ImDrawList* dl, ImFont* f, float sz, ImVec2 pos, ImU32 col, const char* b, const char* e, const TextStyle& s,
              const Shadow* shadow) {
  if (shadow && shadow->color != 0) {
    const float a = static_cast<float>((shadow->color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    struct Tap {
      float dx, dy, w;
    };
    static constexpr Tap kTaps[] = {{0, 0, 0.34f}, {-1, 0, 0.12f}, {1, 0, 0.12f}, {0, -1, 0.1f}, {0, 1, 0.14f}, {0, 2, 0.06f}};
    for (const Tap& t : kTaps)
      runGlyphs(dl, f, sz, ImVec2(pos.x + t.dx, pos.y + shadow->offsetY + t.dy), setAlpha(shadow->color, a * t.w), b, e, s);
  }
  runGlyphs(dl, f, sz, pos, col, b, e, s);
}

}  // namespace

float tabularDigitWidth(float size, int weight) {
  ImFont* f = font(weight);
  return digitCell(f, imguiSize(f, size));
}

ImVec2 textSize(std::string_view s, const TextStyle& style) {
  ImFont* f = font(style.weight);
  const float sz = imguiSize(f, style.size);
  return ImVec2(lineWidth(f, sz, s.data(), s.data() + s.size(), style), lineBox(style));
}

std::string ellipsize(std::string_view s, float maxWidth, float size, int weight) {
  if (textSize(s, size, weight).x <= maxWidth) return std::string(s);
  const float ell = textSize("…", size, weight).x;
  const char* begin = s.data();
  const char* end = s.data() + s.size();
  // Binary search would need codepoint indexing; text here is short, walk back.
  while (end > begin) {
    end = utf8Prev(begin, end);
    if (textSize(std::string_view(begin, static_cast<size_t>(end - begin)), size, weight).x + ell <= maxWidth) break;
  }
  return std::string(begin, end) + "…";
}

std::string ellipsize(std::string_view s, float maxWidth, const TextStyle& style) {
  if (!shaped(style)) return ellipsize(s, maxWidth, style.size, style.weight);
  if (textSize(s, style).x <= maxWidth) return std::string(s);
  const float ell = textSize("…", style).x + style.letterSpacing;
  const char* begin = s.data();
  const char* end = s.data() + s.size();
  while (end > begin) {
    end = utf8Prev(begin, end);
    if (textSize(std::string_view(begin, static_cast<size_t>(end - begin)), style).x + ell <= maxWidth) break;
  }
  return std::string(begin, end) + "…";
}

float drawText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style) {
  ImFont* f = font(style.weight);
  const float sz = imguiSize(f, style.size);
  const float box = style.size * style.lineHeight;
  const ImVec2 pos(topLeft.x, topLeft.y + (box - glyphBoxHeight(style.size, style.weight)) * 0.5f);
  const ImU32 col = resolvedColor(style);
  const char* b = s.data();
  const char* e = s.data() + s.size();
  if (style.shadow) {
    Shadow sh = tokens().onBgTextShadow;
    sh.color = withAlpha(sh.color, style.opacity);
    drawLine(dl, f, sz, pos, col, b, e, style, &sh);
  } else {
    drawLine(dl, f, sz, pos, col, b, e, style, nullptr);
  }
  return lineWidth(f, sz, b, e, style);
}

void text(std::string_view s, const TextStyle& style) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  ImFont* f = font(style.weight);
  const float sz = imguiSize(f, style.size);
  const float box = style.size * style.lineHeight;
  const float glyphH = glyphBoxHeight(style.size, style.weight);
  const ImVec2 start = window->DC.CursorPos;
  const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  std::string cut;
  std::string_view shown = s;
  if (style.ellipsis) {
    cut = ellipsize(s, avail, style);
    shown = cut;
  }
  const float wrapW = style.wrap ? (style.wrapWidth > 0 ? style.wrapWidth : avail) : 0.0f;
  // Split into the lines the font would wrap to, then give each a line box.
  // (Wrap points ignore letter-spacing; tracked text is meant for short lines.)
  const char* b = shown.data();
  const char* e = shown.data() + shown.size();
  float maxW = 0.0f;
  int lines = 0;
  const ImU32 col = resolvedColor(style);
  Shadow sh = tokens().onBgTextShadow;
  sh.color = withAlpha(sh.color, style.opacity);
  while (b <= e) {
    const char* lineEnd = e;
    const char* next = e;
    if (const char* nl = static_cast<const char*>(std::memchr(b, '\n', static_cast<size_t>(e - b)))) {
      lineEnd = nl;
      next = nl + 1;
    }
    if (wrapW > 0) {
      const char* w = f->CalcWordWrapPosition(sz, b, lineEnd, wrapW);
      if (w < lineEnd) {
        lineEnd = (w == b) ? b + 1 : w;
        next = lineEnd;
        while (next < e && (*next == ' ')) ++next;
      }
    }
    const float lw = lineWidth(f, sz, b, lineEnd, style);
    const float regionW = wrapW > 0 ? wrapW : avail;
    const float x = start.x + std::max(0.0f, (regionW - lw) * style.align);
    const ImVec2 pos(std::floor(x), start.y + static_cast<float>(lines) * box + (box - glyphH) * 0.5f);
    drawLine(window->DrawList, f, sz, pos, col, b, lineEnd, style, style.shadow ? &sh : nullptr);
    maxW = std::max(maxW, style.align > 0 ? regionW : lw);
    ++lines;
    if (next >= e) break;
    b = next;
  }
  const ImRect bb(start, ImVec2(start.x + maxW, start.y + box * static_cast<float>(std::max(1, lines))));
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, 0);
}

void gap(float px) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  window->DC.CursorPos.y += px;
  window->DC.CursorMaxPos.y = std::max(window->DC.CursorMaxPos.y, window->DC.CursorPos.y);
}

}  // namespace shiba::ui
