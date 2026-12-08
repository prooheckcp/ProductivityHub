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

}  // namespace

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

float drawText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style) {
  ImFont* f = font(style.weight);
  const float sz = imguiSize(f, style.size);
  const float box = style.size * style.lineHeight;
  const ImVec2 pos(topLeft.x, topLeft.y + (box - sz) * 0.5f);
  const ImU32 col = resolvedColor(style);
  if (style.shadow) {
    Shadow sh = tokens().onBgTextShadow;
    sh.color = withAlpha(sh.color, style.opacity);
    drawTextWithShadow(dl, f, sz, pos, col, s, sh);
  } else {
    dl->AddText(f, sz, pos, col, s.data(), s.data() + s.size());
  }
  return f->CalcTextSizeA(sz, FLT_MAX, 0.0f, s.data(), s.data() + s.size()).x;
}

void text(std::string_view s, const TextStyle& style) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  ImFont* f = font(style.weight);
  const float sz = imguiSize(f, style.size);
  const float box = style.size * style.lineHeight;
  const ImVec2 start = window->DC.CursorPos;
  const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  std::string cut;
  std::string_view shown = s;
  if (style.ellipsis) {
    cut = ellipsize(s, avail, style.size, style.weight);
    shown = cut;
  }
  const float wrapW = style.wrap ? (style.wrapWidth > 0 ? style.wrapWidth : avail) : 0.0f;
  // Split into the lines the font would wrap to, then give each a line box.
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
    const float lw = f->CalcTextSizeA(sz, FLT_MAX, 0.0f, b, lineEnd).x;
    const float regionW = wrapW > 0 ? wrapW : avail;
    const float x = start.x + std::max(0.0f, (regionW - lw) * style.align);
    const ImVec2 pos(std::floor(x), start.y + static_cast<float>(lines) * box + (box - sz) * 0.5f);
    if (style.shadow)
      drawTextWithShadow(window->DrawList, f, sz, pos, col, std::string_view(b, static_cast<size_t>(lineEnd - b)), sh);
    else
      window->DrawList->AddText(f, sz, pos, col, b, lineEnd);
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
