#include "calendar_widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../../widgets/util.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::calendar {

ImU32 colorOf(const std::string& h) { return hex(h); }

ImU32 paletteColor(const std::optional<std::string>& key) { return hex(core::calendarColorHex(key)); }

std::string upper(std::string_view s) {
  std::string out(s);
  for (char& c : out)
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return out;
}

namespace {

// Byte length of the UTF-8 sequence starting at p.
size_t utf8Len(const char* p) {
  const auto c = static_cast<unsigned char>(*p);
  if (c < 0x80) return 1;
  if ((c >> 5) == 0x6) return 2;
  if ((c >> 4) == 0xE) return 3;
  return 4;
}

}  // namespace

float textWidth(std::string_view s, float size, int weight) { return textSize(s, size, weight).x; }

float spacedTextWidth(std::string_view s, float size, int weight, float em) {
  if (em == 0.0f) return textWidth(s, size, weight);
  float w = 0.0f;
  int n = 0;
  for (size_t i = 0; i < s.size();) {
    const size_t l = std::min(utf8Len(s.data() + i), s.size() - i);
    w += textWidth(s.substr(i, l), size, weight);
    ++n;
    i += l;
  }
  // CSS adds the spacing after every character, the last one included.
  return w + static_cast<float>(n) * em * size;
}

float drawSpacedText(ImDrawList* dl, ImVec2 topLeft, std::string_view s, const TextStyle& style, float em) {
  if (em == 0.0f) return drawText(dl, topLeft, s, style);
  float x = topLeft.x;
  for (size_t i = 0; i < s.size();) {
    const size_t l = std::min(utf8Len(s.data() + i), s.size() - i);
    x += drawText(dl, ImVec2(x, topLeft.y), s.substr(i, l), style) + em * style.size;
    i += l;
  }
  return x - topLeft.x;
}

float baselineOffset(float size, int weight, float lineHeight) {
  ImFont* f = font(weight);
  const float sz = imguiSize(f, size);
  ImFontBaked* baked = f->GetFontBaked(sz);
  const float box = size * lineHeight;
  return (box - sz) * 0.5f + (baked ? baked->Ascent : sz * 0.8f);
}

std::vector<std::string> wrapLines(std::string_view s, float width, float size, int weight, int maxLines) {
  std::vector<std::string> lines;
  ImFont* f = font(weight);
  const float sz = imguiSize(f, size);
  const char* b = s.data();
  const char* e = s.data() + s.size();
  width = std::max(1.0f, width);
  while (b < e && static_cast<int>(lines.size()) < maxLines) {
    const char* lineEnd = f->CalcWordWrapPosition(sz, b, e, width);
    if (lineEnd == b) lineEnd = b + utf8Len(b);
    const char* next = lineEnd;
    while (next < e && *next == ' ') ++next;
    std::string line(b, lineEnd);
    while (!line.empty() && line.back() == ' ') line.pop_back();
    if (static_cast<int>(lines.size()) == maxLines - 1 && next < e) {
      // Last allowed line and text remains: clamp with an ellipsis.
      line = ellipsize(std::string(b, e), width, size, weight);
      lines.push_back(line);
      return lines;
    }
    lines.push_back(std::move(line));
    b = next;
  }
  if (lines.empty()) lines.emplace_back();
  return lines;
}

Hit hitRect(ImGuiID id, const ImRect& r, bool overlap) {
  Hit h;
  if (r.GetWidth() <= 0 || r.GetHeight() <= 0) return h;
  if (overlap) ImGui::SetNextItemAllowOverlap();
  if (!ImGui::ItemAdd(r, id)) return h;
  h.pressed = ImGui::ButtonBehavior(r, id, &h.hovered, &h.held, overlap ? ImGuiButtonFlags_AllowOverlap : 0);
  h.activated = ImGui::IsItemActivated();
  return h;
}

Hit hitRect(const char* id, const ImRect& r, bool overlap) { return hitRect(ImGui::GetID(id), r, overlap); }

ImVec2 boxSize(std::string_view label, const BoxStyle& s) {
  const float tw = label.empty() ? 0.0f : textWidth(label, s.fontSize, s.weight);
  const float cw = tw + (s.icon ? s.iconSize + (label.empty() ? 0.0f : s.iconGap) : 0.0f);
  const float bw = s.border ? 1.0f : 0.0f;
  const float w = s.width > 0 ? s.width : cw + 2 * s.padding.x + 2 * bw;
  const float h = s.height > 0 ? s.height
                               : std::max(s.fontSize * s.lineHeight, s.icon ? s.iconSize : 0.0f) + 2 * s.padding.y + 2 * bw;
  return ImVec2(w, h);
}

bool boxButton(const char* idStr, std::string_view label, const BoxStyle& s) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const ImVec2 size = boxSize(label, s);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID(idStr);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  bool pressed = false;
  if (!s.disabled) pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  ImDrawList* dl = window->DrawList;
  const float alpha = s.disabled ? 0.5f : 1.0f;
  // Hover/press ease (120-180ms) instead of snapping between colours.
  const detail::Interaction ia = detail::interaction(id, hovered, held);
  if (s.gradient) {
    fillAccentSheen(dl, bb.Min, bb.Max, s.radius, alpha);
    if (ia.hover > 0.01f) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(IM_COL32(255, 255, 255, 26), ia.hover), s.radius);
  } else {
    ImU32 bg = s.bg;
    if (s.bgHover) bg = detail::lerpColor(s.bg ? s.bg : (s.bgHover & ~IM_COL32_A_MASK), s.bgHover, ia.hover);
    if (bg) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(bg, alpha), s.radius);
  }
  if (ia.press > 0.01f) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, ia.press), s.radius);
  ImU32 border = s.border;
  if (s.borderHover) border = detail::lerpColor(s.border ? s.border : (s.borderHover & ~IM_COL32_A_MASK), s.borderHover, ia.hover);
  if (border) dl->AddRect(bb.Min, bb.Max, withAlpha(border, alpha), s.radius, 1.0f);
  const ImU32 col = withAlpha(hovered && s.textHover ? s.textHover : (s.text ? s.text : t.textPrimary), alpha);
  const float tw = label.empty() ? 0.0f : textWidth(label, s.fontSize, s.weight);
  const float cw = tw + (s.icon ? s.iconSize + (label.empty() ? 0.0f : s.iconGap) : 0.0f);
  const float bw = s.border ? 1.0f : 0.0f;
  float x = s.centered ? std::round(bb.Min.x + (size.x - cw) * 0.5f) : bb.Min.x + bw + s.padding.x;
  const float lineH = s.fontSize * s.lineHeight;
  const float cy = (bb.Min.y + bb.Max.y) * 0.5f;
  if (s.icon) {
    drawIcon(dl, *s.icon, ImVec2(x, std::round(cy - s.iconSize * 0.5f)), s.iconSize, col);
    x += s.iconSize + s.iconGap;
  }
  if (!label.empty()) drawText(dl, ImVec2(x, cy - lineH * 0.5f), label, TextStyle{s.fontSize, s.weight, col, s.lineHeight});
  return pressed;
}

float richText(const std::vector<Run>& runs, float size, ImU32 color, float lineHeight, float wrapWidth) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImVec2 start = window->DC.CursorPos;
  const float lineH = size * lineHeight;
  float x = 0.0f;
  int line = 0;
  const float space = textWidth(" ", size, 400);
  for (const Run& run : runs) {
    // Split each run into words, keeping track of leading/trailing spaces.
    const std::string& s = run.text;
    size_t i = 0;
    while (i < s.size()) {
      if (s[i] == ' ') {
        if (x > 0) x += space;
        ++i;
        continue;
      }
      size_t j = i;
      while (j < s.size() && s[j] != ' ') ++j;
      const std::string_view word(s.data() + i, j - i);
      const float w = textWidth(word, size, run.weight);
      if (x > 0 && x + w > wrapWidth) {
        ++line;
        x = 0;
      }
      drawText(window->DrawList, ImVec2(start.x + x, start.y + static_cast<float>(line) * lineH), word,
               TextStyle{size, run.weight, color, lineHeight});
      x += w;
      i = j;
    }
  }
  const float h = static_cast<float>(line + 1) * lineH;
  const ImRect bb(start, ImVec2(start.x + wrapWidth, start.y + h));
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, 0);
  return h;
}

void drawSwatch(ImDrawList* dl, ImVec2 min, float size, ImU32 color, bool active) {
  const Tokens& t = tokens();
  const ImVec2 c(min.x + size * 0.5f, min.y + size * 0.5f);
  const float r = size * 0.5f;
  if (active) {
    // border 2px var(--surface) + box-shadow 0 0 0 2px var(--text-primary)
    // a ring with a gap around the (slightly smaller) swatch
    dl->AddCircle(c, r + 1.0f, t.textPrimary, 32, 2.0f);
    dl->AddCircleFilled(c, r - 2.0f, color, 32);
  } else {
    // border 2px transparent (the background shows through it) + 1px inset ring
    dl->AddCircleFilled(c, r, color, 32);
    dl->AddCircle(c, r - 0.5f, t.border, 32, 1.0f);
  }
}

void openExternal(const char* url) {
  ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
  if (pio.Platform_OpenInShellFn) pio.Platform_OpenInShellFn(ImGui::GetCurrentContext(), url);
}

}  // namespace shiba::ui::calendar
