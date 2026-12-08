#include "stats_widgets.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "app_icons.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/card.hpp"

namespace shiba::ui::stats {
namespace {

constexpr float kPi = 3.14159265358979f;

// Keeps a measured value in window storage and asks for one more frame when it moves.
float remembered(ImGuiID key, float fallback = 0.0f) { return ImGui::GetCurrentWindow()->StateStorage.GetFloat(key, fallback); }
void remember(ImGuiID key, float value) {
  ImGuiStorage& st = ImGui::GetCurrentWindow()->StateStorage;
  if (std::fabs(st.GetFloat(key, -1.0f) - value) > 0.5f) {
    st.SetFloat(key, value);
    requestRedraw();
  }
}

// A plain clickable box (a <button> with no chrome of its own).
bool hitBox(const ImRect& bb, ImGuiID id, bool* hovered) {
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) {
    *hovered = false;
    return false;
  }
  bool held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, hovered, &held);
  if (*hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  return pressed;
}

// UTF-8 aware `value.length > 16 ? value.slice(0, 15) + '…' : value` (code points
// standing in for UTF-16 units).
std::string truncateLabel(const std::string& value) {
  std::vector<size_t> starts;
  for (size_t i = 0; i < value.size(); ++i)
    if ((static_cast<unsigned char>(value[i]) & 0xC0) != 0x80) starts.push_back(i);
  if (starts.size() <= 16) return value;
  return value.substr(0, starts[15]) + "…";
}

// ---- languageIcons.tsx letter badges ----------------------------------------------------------

struct Badge {
  const char* label;
  const char* bg;
  const char* fg;
};

const std::map<std::string, Badge>& languageBadges() {
  static const std::map<std::string, Badge> m = {
      {"JavaScript", {"JS", "#f0db4f", "#1a1a1a"}}, {"TypeScript", {"TS", "#3178c6", "#ffffff"}},
      {"Python", {"PY", "#3776ab", "#ffffff"}}, {"Java", {"JAVA", "#ea2d2e", "#ffffff"}},
      {"C", {"C", "#5c6bc0", "#ffffff"}}, {"C++", {"C++", "#00599c", "#ffffff"}},
      {"C#", {"C#", "#68217a", "#ffffff"}}, {"Go", {"GO", "#00acd7", "#1a1a1a"}},
      {"Rust", {"RS", "#dea584", "#1a1a1a"}}, {"Ruby", {"RB", "#cc342d", "#ffffff"}},
      {"PHP", {"PHP", "#777bb4", "#ffffff"}}, {"Swift", {"SW", "#f05138", "#ffffff"}},
      {"Kotlin", {"KT", "#7f52ff", "#ffffff"}}, {"Dart", {"DART", "#0175c2", "#ffffff"}},
      {"HTML", {"HTML", "#e34f26", "#ffffff"}}, {"CSS", {"CSS", "#264de4", "#ffffff"}},
      {"SCSS", {"SCSS", "#cc6699", "#ffffff"}}, {"Sass", {"SASS", "#cf649a", "#ffffff"}},
      {"Less", {"LESS", "#1d365d", "#ffffff"}}, {"JSON", {"JSON", "#8a8a8a", "#1a1a1a"}},
      {"YAML", {"YML", "#cb171e", "#ffffff"}}, {"Markdown", {"MD", "#083fa1", "#ffffff"}},
      {"Shell", {"SH", "#4eaa25", "#ffffff"}}, {"SQL", {"SQL", "#e38c00", "#1a1a1a"}},
      {"Vue", {"VUE", "#41b883", "#ffffff"}}, {"XML", {"XML", "#ff6600", "#ffffff"}},
      {"Dockerfile", {"DKR", "#2496ed", "#ffffff"}}, {"Lua", {"LUA", "#00008b", "#ffffff"}},
      {"Luau", {"LUAU", "#00a2ff", "#1a1a1a"}}, {"Perl", {"PL", "#39457e", "#ffffff"}},
      {"R", {"R", "#276dc3", "#ffffff"}}, {"Scala", {"SC", "#dc322f", "#ffffff"}},
      {"Haskell", {"HS", "#5e5086", "#ffffff"}}, {"Elixir", {"EX", "#4b275f", "#ffffff"}},
      {"Clojure", {"CLJ", "#5881d8", "#1a1a1a"}}, {"ClojureScript", {"CLJS", "#5881d8", "#1a1a1a"}},
      {"PowerShell", {"PS1", "#012456", "#ffffff"}}, {"Objective-C", {"OBJC", "#438eff", "#1a1a1a"}},
      {"Objective-C++", {"OBJC", "#438eff", "#1a1a1a"}}, {"TOML", {"TOML", "#9c4221", "#ffffff"}},
      {"INI", {"INI", "#6d6d6d", "#ffffff"}}, {"Batch", {"BAT", "#4d4d4d", "#ffffff"}},
      {"Gradle", {"GRDL", "#02303a", "#ffffff"}}, {"Groovy", {"GRVY", "#4298b8", "#1a1a1a"}},
      {"Visual Basic", {"VB", "#945db7", "#ffffff"}}, {"F#", {"F#", "#378bba", "#ffffff"}},
      {"Elm", {"ELM", "#1293d8", "#1a1a1a"}}, {"Erlang", {"ERL", "#a90533", "#ffffff"}},
      {"Julia", {"JL", "#9558b2", "#ffffff"}}, {"Nim", {"NIM", "#ffc200", "#1a1a1a"}},
      {"Zig", {"ZIG", "#f7a41d", "#1a1a1a"}}, {"Protocol Buffers", {"PROTO", "#4285f4", "#ffffff"}},
      {"GraphQL", {"GQL", "#e10098", "#ffffff"}}, {"Terraform", {"TF", "#7b42bc", "#ffffff"}},
      {"Svelte", {"SV", "#ff3e00", "#ffffff"}}, {"Astro", {"AST", "#ff5d01", "#1a1a1a"}},
      {"Plain Text", {"TXT", "#9e9e9e", "#1a1a1a"}}, {"Other", {"?", "#9e9e9e", "#1a1a1a"}},
  };
  return m;
}

// ---- recharts pieces ---------------------------------------------------------------------------

// recharts-scale getNiceTickValues([0, max], tickCount 5, allowDecimals true).
std::vector<double> niceTicks(double max) {
  if (max <= 0) return {0, 1, 2, 3, 4};
  auto formatStep = [](double rough, int correction) {
    const int digitCount = static_cast<int>(std::floor(std::log10(rough))) + 1;
    const double digitValue = std::pow(10.0, digitCount);
    const double ratio = rough / digitValue;
    const double scale = digitCount != 1 ? 0.05 : 0.1;
    const double amended = (std::ceil(ratio / scale - 1e-9) + correction) * scale;
    return amended * digitValue;
  };
  for (int correction = 0; correction < 20; ++correction) {
    const double step = formatStep(max / 4.0, correction);
    int up = static_cast<int>(std::ceil(max / step - 1e-9));
    const int count = up + 1;
    if (count > 5) continue;
    up += 5 - count;
    std::vector<double> ticks;
    for (int i = 0; i <= up; ++i) ticks.push_back(step * i);
    return ticks;
  }
  return {0, max};
}

void dashedHLine(ImDrawList* dl, float x0, float x1, float y, ImU32 col) {
  for (float x = x0; x < x1; x += 6.0f) dl->AddLine(ImVec2(x, y), ImVec2(std::min(x + 3.0f, x1), y), col, 1.0f);
}

// Recharts' default tooltip: white box, #ccc border, padding 10, the label then
// "name : value" in the series colour. Follows the mouse (offset 10).
void chartTooltip(const std::string& label, const std::string& name, const std::string& value, ImU32 color) {
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const std::string item = name + " : " + value;
  const float fs = 14.0f;
  const float lineH = fs * 1.5f;
  const float labelW = label.empty() ? 0.0f : textSize(label, fs).x;
  const float itemW = textSize(item, fs).x;
  const float w = std::max(labelW, itemW) + 20.0f + 2.0f;
  const float h = (label.empty() ? 0.0f : lineH) + 4.0f + lineH + 4.0f + 20.0f + 2.0f;
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImVec2 pos(mouse.x + 10.0f, mouse.y + 10.0f);
  if (pos.x + w > vp->Pos.x + vp->Size.x) pos.x = mouse.x - 10.0f - w;
  if (pos.y + h > vp->Pos.y + vp->Size.y) pos.y = mouse.y - 10.0f - h;
  dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), IM_COL32_WHITE);
  dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), hex("#cccccc"));
  float y = pos.y + 11.0f;
  if (!label.empty()) {
    drawText(dl, ImVec2(pos.x + 11.0f, y), label, TextStyle{fs, 400, IM_COL32(0, 0, 0, 255)});
    y += lineH;
  }
  drawText(dl, ImVec2(pos.x + 11.0f, y + 4.0f), item, TextStyle{fs, 400, color});
}

// Text whose baseline ends at `anchor`, rotated by `degrees` around it (an SVG
// <text text-anchor="end" transform="rotate(...)">).
void drawRotatedText(ImDrawList* dl, ImVec2 anchor, const std::string& s, float cssPx, ImU32 color, float degrees) {
  ImFont* f = font(400);
  const float sz = imguiSize(f, cssPx);
  const float w = f->CalcTextSizeA(sz, FLT_MAX, 0.0f, s.c_str()).x;
  const float ascent = f->GetFontBaked(sz)->Ascent;
  const int start = dl->VtxBuffer.Size;
  dl->AddText(f, sz, ImVec2(anchor.x - w, anchor.y - ascent), color, s.c_str());
  rotateVertices(dl, start, anchor, degrees * kPi / 180.0f);
}

ImVec2 polar(ImVec2 c, float r, float angleDeg) {
  // recharts polarToCartesian: angles grow counter-clockwise from 3 o'clock.
  const float a = -angleDeg * kPi / 180.0f;
  return ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
}

void sectorPath(ImDrawList* dl, ImVec2 c, float inner, float outer, float a0, float a1) {
  const int steps = std::max(2, static_cast<int>(std::ceil(std::fabs(a1 - a0) / 3.0f)));
  for (int i = 0; i <= steps; ++i) dl->PathLineTo(polar(c, outer, a0 + (a1 - a0) * i / steps));
  for (int i = steps; i >= 0; --i) dl->PathLineTo(polar(c, inner, a0 + (a1 - a0) * i / steps));
}

}  // namespace

// ---- Small pieces -------------------------------------------------------------------------------

ImU32 chartPalette(size_t index) {
  static const ImU32 palette[8] = {hex("#6366f1"), hex("#06b6d4"), hex("#f97316"), hex("#22c55e"),
                                   hex("#a855f7"), hex("#f43f5e"), hex("#f59e0b"), hex("#1e293b")};
  return palette[index % 8];
}

void drawLanguageIcon(ImDrawList* dl, ImVec2 pos, const std::string& language, float size) {
  // Prefer a real bundled PNG logo; fall back to the coloured letter badge, then the code icon.
  if (auto tex = languageIcon(language)) {
    drawImage(dl, *tex, pos, ImVec2(pos.x + size, pos.y + size), ImageFit::Contain, 4.0f);
    return;
  }
  const auto it = languageBadges().find(language);
  if (it == languageBadges().end()) {
    drawIcon(dl, IconId::Code, pos, size, tokens().textSecondary);
    return;
  }
  // <svg viewBox="0 0 24 24"><rect x=1 y=1 w=22 h=22 rx=5/><text x=12 y=16 ...>
  const Badge& b = it->second;
  const float k = size / 24.0f;
  dl->AddRectFilled(ImVec2(pos.x + k, pos.y + k), ImVec2(pos.x + 23 * k, pos.y + 23 * k), hex(b.bg), 5 * k);
  const size_t len = std::string(b.label).size();
  const float fs = (len > 3 ? 6.5f : len > 2 ? 7.5f : 10.0f) * k;
  ImFont* f = font(700);
  const float sz = imguiSize(f, fs);
  const float w = f->CalcTextSizeA(sz, FLT_MAX, 0.0f, b.label).x;
  const float ascent = f->GetFontBaked(sz)->Ascent;
  dl->AddText(f, sz, ImVec2(pos.x + 12 * k - w * 0.5f, pos.y + 16 * k - ascent), hex(b.fg), b.label);
}

void drawMedal(ImDrawList* dl, ImVec2 center, int index, float size) {
  // 🥇🥈🥉 as the system emoji font draws them: a ribbon above a metal disc.
  static const char* metals[3][3] = {{"#f9d84a", "#e3a417", "#a8740a"},
                                     {"#e8eef3", "#b5c0c9", "#7d8a95"},
                                     {"#f0b27a", "#c9783a", "#8a4b1d"}};
  const char* const* m = metals[std::clamp(index, 0, 2)];
  const float r = size * 0.32f;
  const ImVec2 disc(center.x, center.y + size * 0.14f);
  // Ribbon: two straps meeting behind the disc.
  const float top = center.y - size * 0.5f + 1.0f;
  dl->AddQuadFilled(ImVec2(center.x - size * 0.34f, top), ImVec2(center.x - size * 0.08f, top),
                    ImVec2(center.x + size * 0.06f, disc.y - r * 0.6f), ImVec2(center.x - size * 0.16f, disc.y - r * 0.6f),
                    hex("#3b82f6"));
  dl->AddQuadFilled(ImVec2(center.x + size * 0.08f, top), ImVec2(center.x + size * 0.34f, top),
                    ImVec2(center.x + size * 0.16f, disc.y - r * 0.6f), ImVec2(center.x - size * 0.06f, disc.y - r * 0.6f),
                    hex("#ef4444"));
  dl->AddCircleFilled(disc, r, hex(m[1]), 24);
  dl->AddCircle(disc, r - 0.5f, hex(m[2]), 24, 1.0f);
  dl->AddCircleFilled(disc, r * 0.68f, hex(m[0]), 24);
  const std::string n = std::to_string(index + 1);
  ImFont* f = font(700);
  const float sz = imguiSize(f, r * 1.25f);
  const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0.0f, n.c_str());
  dl->AddText(f, sz, ImVec2(disc.x - ts.x * 0.5f, disc.y - ts.y * 0.5f), hex(m[2]), n.c_str());
}

void sectionTitle(const std::string& title) {
  text(title, TextStyle{14.5f, 650, tokens().textPrimary, 1.5f, true});
  gap(14);
}

void statsNote(const std::string& note) { text(note, TextStyle{13.0f, 400, tokens().textSecondary, 1.6f, true}); }

void bigNumber(const std::string& value) { text(value, TextStyle{36.0f, 700, tokens().textPrimary, 1.5f}); }

// ---- .stats-range ----------------------------------------------------------------------------------

namespace {
constexpr float kPillFont = 12.5f, kPillPadY = 6.0f, kPillGap = 3.0f, kPillOuterPad = 4.0f;
float optionWidth(const PillOption& o) {
  if (o.label.empty()) return 15.0f + 20.0f;  // padding 6px 10px around a 15px icon
  return textSize(o.label, kPillFont, 600).x + 24.0f;
}
}  // namespace

float pillGroupWidth(const std::vector<PillOption>& options) {
  float w = 2 * kPillOuterPad + 2.0f;
  for (size_t i = 0; i < options.size(); ++i) w += optionWidth(options[i]) + (i ? kPillGap : 0.0f);
  return w;
}

int pillGroup(const char* idStr, const std::vector<PillOption>& options, std::vector<ImRect>* rects) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  const float optH = kPillFont * 1.5f + 2 * kPillPadY;
  const ImVec2 start = window->DC.CursorPos;
  const ImRect outer(start, ImVec2(start.x + pillGroupWidth(options), start.y + optH + 2 * kPillOuterPad + 2.0f));
  ImDrawList* dl = window->DrawList;
  dl->AddRectFilled(outer.Min, outer.Max, t.surfaceSunken, outer.GetHeight() * 0.5f);
  dl->AddRect(outer.Min, outer.Max, t.border, outer.GetHeight() * 0.5f);
  int clicked = -1;
  float x = start.x + 1.0f + kPillOuterPad;
  const float y = start.y + 1.0f + kPillOuterPad;
  if (rects) rects->clear();
  for (size_t i = 0; i < options.size(); ++i) {
    const PillOption& o = options[i];
    const float w = optionWidth(o);
    const ImRect bb(ImVec2(x, y), ImVec2(x + w, y + optH));
    if (rects) rects->push_back(bb);
    ImGui::SetCursorScreenPos(bb.Min);
    bool hovered = false;
    if (hitBox(bb, ImGui::GetID(static_cast<int>(i)), &hovered)) clicked = static_cast<int>(i);
    const ImGuiID animId = ImGui::GetID(static_cast<int>(i) + 1000);
    const float activeT = tween(animId, o.active ? 1.0f : 0.0f, 140);
    if (activeT > 0.0f) {
      ImDrawList* fill = dl;
      const int vtx = fill->VtxBuffer.Size;
      fillAccentGradient(fill, bb.Min, bb.Max, optH * 0.5f);
      if (activeT < 1.0f)
        for (int v = vtx; v < fill->VtxBuffer.Size; ++v) fill->VtxBuffer[v].col = withAlpha(fill->VtxBuffer[v].col, activeT);
    }
    const ImU32 idle = hovered ? t.textPrimary : t.textSecondary;
    const ImU32 col = mix(t.accentContrast, idle, activeT);
    if (o.label.empty()) {
      if (o.icon) drawIcon(dl, *o.icon, ImVec2(bb.Min.x + 10.0f, bb.Min.y + (optH - 15.0f) * 0.5f), 15.0f, col);
    } else {
      drawText(dl, ImVec2(bb.Min.x + 12.0f, bb.Min.y + kPillPadY), o.label, TextStyle{kPillFont, 600, col});
    }
    x += w + kPillGap;
  }
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(outer.GetSize());
  ImGui::PopID();
  return clicked;
}

// ---- .stats-columns ----------------------------------------------------------------------------------

void cardGrid(const char* idStr, int columns, float gapPx, const std::vector<GridCell>& cells) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImGui::PushID(idStr);
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  const int cols = std::max(1, columns);
  const float colW = std::floor((avail - gapPx * (cols - 1)) / cols);
  float y = start.y;
  for (size_t rowStart = 0; rowStart < cells.size(); rowStart += static_cast<size_t>(cols)) {
    const size_t rowEnd = std::min(cells.size(), rowStart + static_cast<size_t>(cols));
    float rowH = 0.0f;
    for (size_t i = rowStart; i < rowEnd; ++i) rowH = std::max(rowH, remembered(ImGui::GetID(static_cast<int>(i) + 5000)));
    float bottom = y;
    for (size_t i = rowStart; i < rowEnd; ++i) {
      ImGui::SetCursorScreenPos(ImVec2(start.x + static_cast<float>(i - rowStart) * (colW + gapPx), y));
      CardOptions o;
      o.width = colW;
      o.minHeight = rowH;
      const int vtx = window->DrawList->VtxBuffer.Size;
      ImGui::PushID(static_cast<int>(i));
      beginCard("##cell", o);
      ImGui::BeginGroup();
      cells[i].draw();
      ImGui::EndGroup();
      // Natural height (content + padding) for next frame's shared row height.
      const float natural = ImGui::GetItemRectSize().y + 2 * o.padding.y;
      endCard();
      ImGui::PopID();
      remember(ImGui::GetID(static_cast<int>(i) + 5000), natural);
      if (cells[i].alpha < 1.0f) {
        ImDrawList* dl = window->DrawList;
        for (int v = vtx; v < dl->VtxBuffer.Size; ++v) dl->VtxBuffer[v].col = withAlpha(dl->VtxBuffer[v].col, cells[i].alpha);
      }
      bottom = std::max(bottom, ImGui::GetItemRectMax().y);
    }
    y = bottom + (rowEnd < cells.size() ? gapPx : 0.0f);
  }
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, y - start.y));
  ImGui::PopID();
}

void statsColumns(const char* idStr, const std::function<void()>& left, const std::function<void()>& right) {
  std::vector<GridCell> cells{{left}};
  if (right) cells.push_back({right});
  cardGrid(idStr, 2, 16.0f, cells);
  gap(16);  // margin-bottom
}

// ---- .stats-list ---------------------------------------------------------------------------------------

bool statsListRow(const char* idStr, const std::string& label, float fraction, const std::string& value,
                  const ListRowOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float avail = ImGui::GetContentRegionAvail().x;
  const float rowH = std::max(12.5f * 1.5f, o.labelIcon ? o.iconSize : 0.0f);
  const ImVec2 p = window->DC.CursorPos;
  const ImRect row(p, ImVec2(p.x + avail, p.y + rowH));
  const ImRect labelBox(p, ImVec2(p.x + 100.0f, p.y + rowH));
  bool hovered = false, pressed = false;
  if (o.mode == ListRowOptions::Mode::RowButton) {
    pressed = hitBox(row, id, &hovered);
  } else if (o.mode == ListRowOptions::Mode::LabelButton) {
    // The label button is only as wide as its text (text-align left, inside a 100px cell).
    const float tw = std::min(100.0f, textSize(label, 12.5f).x);
    ImGui::SetCursorScreenPos(p);
    pressed = hitBox(ImRect(p, ImVec2(p.x + tw, p.y + rowH)), id, &hovered);
    ImGui::SetCursorScreenPos(p);
    ImGui::ItemSize(row);
  } else {
    ImGui::ItemSize(row);
    ImGui::ItemAdd(row, id);
  }
  ImDrawList* dl = window->DrawList;
  const ImU32 labelCol = hovered ? t.accent : t.textPrimary;
  float lx = p.x;
  if (o.labelIcon) {
    o.labelIcon(dl, ImVec2(lx, p.y + (rowH - o.iconSize) * 0.5f), o.iconSize);
    lx += o.iconSize + 8.0f;
  }
  const float labelW = labelBox.Max.x - lx;
  const std::string shown = ellipsize(label, labelW, 12.5f, 400);
  const float ly = p.y + (rowH - 12.5f * 1.5f) * 0.5f;
  const float drawnW = drawText(dl, ImVec2(lx, ly), shown, TextStyle{12.5f, 400, labelCol});
  if (hovered && o.mode == ListRowOptions::Mode::LabelButton) {
    const float uy = std::round(ly + 12.5f * 1.5f * 0.5f + 12.5f * 0.42f);
    dl->AddLine(ImVec2(lx, uy), ImVec2(lx + drawnW, uy), labelCol, 1.0f);
  }
  // Bar track: 8px, radius 999, sunken; fill: accent gradient.
  const float trackX0 = p.x + 100.0f + 10.0f;
  const float trackX1 = p.x + avail - 64.0f - 10.0f;
  const float ty = p.y + (rowH - 8.0f) * 0.5f;
  dl->AddRectFilled(ImVec2(trackX0, ty), ImVec2(trackX1, ty + 8.0f), t.surfaceSunken, 4.0f);
  const float fw = (trackX1 - trackX0) * std::clamp(fraction, 0.0f, 1.0f);
  if (fw > 0.5f) fillAccentGradient(dl, ImVec2(trackX0, ty), ImVec2(trackX0 + fw, ty + 8.0f), 4.0f);
  const float vw = textSize(value, 12.0f, 600).x;
  drawText(dl, ImVec2(p.x + avail - vw, p.y + (rowH - 18.0f) * 0.5f), value, TextStyle{12.0f, 600, t.textSecondary});
  return pressed;
}

// ---- .leaderboard ----------------------------------------------------------------------------------------

void leaderboard(const char* idStr, int count, float rowHeight, const std::function<void(int)>& drawRow) {
  const float contentH = count * rowHeight + std::max(0, count - 1) * 8.0f;
  const float h = std::min(contentH, 360.0f);
  const float w = ImGui::GetContentRegionAvail().x;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8.0f);
  ImGui::BeginChild(idStr, ImVec2(w, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  for (int i = 0; i < count; ++i) {
    if (i) gap(8);
    ImGui::PushID(i);
    drawRow(i);
    ImGui::PopID();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
}

bool leaderboardRow(const char* idStr, int index, const std::function<void(ImDrawList*, ImVec2)>& drawIconFn, float iconSize,
                    const std::string& label, const std::string& value, bool rowButton) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float avail = ImGui::GetContentRegionAvail().x;
  const float rowH = std::max({13.0f * 1.5f, iconSize, 18.0f});
  const ImVec2 p = window->DC.CursorPos;
  const ImRect row(p, ImVec2(p.x + avail, p.y + rowH));
  const float valueW = textSize(value, 12.0f, 600).x;
  // rank (20) | gap 10 | app button (flex 1) | gap 10 | value
  const ImRect appBox(ImVec2(p.x + 30.0f, p.y), ImVec2(p.x + avail - valueW - 10.0f, p.y + rowH));
  bool hovered = false;
  ImGui::SetCursorScreenPos(p);
  const bool pressed = hitBox(rowButton ? row : appBox, id, &hovered);
  if (!rowButton) {
    ImGui::SetCursorScreenPos(p);
    ImGui::ItemSize(row);
  }
  ImDrawList* dl = window->DrawList;
  if (rowButton) {
    const float bgT = tween(id + 1, hovered ? 1.0f : 0.0f, 120);
    if (bgT > 0.0f) dl->AddRectFilled(row.Min, row.Max, withAlpha(t.surfaceHover, bgT), t.radiusSm);
  }
  // Rank: medal for the top three, else the number (13px / 700 tertiary, centred in 20px).
  if (index < 3) {
    drawMedal(dl, ImVec2(p.x + 10.0f, p.y + rowH * 0.5f), index, 16.0f);
  } else {
    const std::string n = std::to_string(index + 1);
    const float nw = textSize(n, 13.0f, 700).x;
    drawText(dl, ImVec2(p.x + 10.0f - nw * 0.5f, p.y + (rowH - 19.5f) * 0.5f), n, TextStyle{13.0f, 700, t.textTertiary});
  }
  drawIconFn(dl, ImVec2(appBox.Min.x, p.y + (rowH - iconSize) * 0.5f));
  const float lx = appBox.Min.x + iconSize + 10.0f;
  const ImU32 labelCol = mix(t.accent, t.textPrimary, tween(id + 2, hovered && !rowButton ? 1.0f : 0.0f, 120));
  drawText(dl, ImVec2(lx, p.y + (rowH - 19.5f) * 0.5f), ellipsize(label, appBox.Max.x - lx, 13.0f, 400),
           TextStyle{13.0f, 400, labelCol});
  drawText(dl, ImVec2(row.Max.x - valueW, p.y + (rowH - 18.0f) * 0.5f), value, TextStyle{12.0f, 600, t.textSecondary});
  return pressed;
}

// ---- StatsChart / CodeLanguageChart -------------------------------------------------------------------------

std::vector<ChartEntry> chartEntries(const std::vector<StatsEntry>& entries) {
  std::vector<ChartEntry> out;
  for (const StatsEntry& e : entries) out.push_back({e.key, e.label, e.ms, e.appPath, e.category});
  return out;
}

std::vector<ChartEntry> chartEntries(const std::vector<CodeStatsEntry>& entries) {
  std::vector<ChartEntry> out;
  for (const CodeStatsEntry& e : entries) out.push_back({e.key, e.label, e.ms, std::nullopt, std::nullopt});
  return out;
}

std::vector<ChartEntry> chartEntries(const std::vector<AppDetailBucket>& entries) {
  std::vector<ChartEntry> out;
  for (const AppDetailBucket& e : entries) out.push_back({e.key, e.label, e.ms, std::nullopt, std::nullopt});
  return out;
}

namespace {

// The icon a tick / legend item carries, or false when there is none to draw.
bool tickIcon(const ChartEntry& e, ChartTicks ticks, std::shared_ptr<Texture>* tex) {
  if (ticks == ChartTicks::AppIcons) {
    *tex = appIconTexture(e.appPath);
    return *tex != nullptr;
  }
  return ticks == ChartTicks::Language;
}

std::optional<std::string> pieChart(const char* idStr, const std::vector<ChartEntry>& shown, const std::vector<double>& minutes,
                                    const ChartOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const Tokens& t = tokens();
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 start = window->DC.CursorPos;
  constexpr float kHeight = 260.0f;
  ImDrawList* dl = window->DrawList;

  // Legend (.stats-chart__legend): centred wrapping rows, gap 10px 16px, margin-top 8.
  struct Item {
    float w;
    bool icon;
    std::shared_ptr<Texture> tex;
  };
  std::vector<Item> items;
  for (const ChartEntry& e : shown) {
    Item it{};
    it.icon = tickIcon(e, o.ticks, &it.tex);
    it.w = 8.0f + 6.0f + (it.icon ? 14.0f + 6.0f : 0.0f) + textSize(e.label, 12.0f).x;
    items.push_back(it);
  }
  std::vector<std::pair<size_t, size_t>> rows;  // [begin, end)
  {
    size_t b = 0;
    float rowW = 0;
    for (size_t i = 0; i < items.size(); ++i) {
      const float add = (i > b ? 16.0f : 0.0f) + items[i].w;
      if (i > b && rowW + add > width) {
        rows.push_back({b, i});
        b = i;
        rowW = items[i].w;
      } else {
        rowW += add;
      }
    }
    if (b < items.size()) rows.push_back({b, items.size()});
  }
  const float itemH = 18.0f;
  const float legendH = 8.0f + rows.size() * itemH + (rows.empty() ? 0 : (rows.size() - 1) * 10.0f);
  // The SVG surface clips (svg:not(:root) { overflow: hidden }); the HTML legend sits on top.
  dl->PushClipRect(start, ImVec2(start.x + width, start.y + kHeight), true);
  // Pie: innerRadius 50, outerRadius 90, paddingAngle 2, from 0° counter-clockwise.
  const ImVec2 c(start.x + width * 0.5f, start.y + 5.0f + (kHeight - 10.0f - legendH) * 0.5f);
  double sum = 0;
  int nonZero = 0;
  for (double m : minutes) {
    sum += m;
    if (m != 0) ++nonZero;
  }
  const float totalAngle = 360.0f - 2.0f * nonZero;
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const bool windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) || ImGui::IsWindowHovered();
  const float dx = mouse.x - c.x, dy = mouse.y - c.y;
  const float mr = std::sqrt(dx * dx + dy * dy);
  float mouseAngle = -std::atan2(dy, dx) * 180.0f / kPi;
  if (mouseAngle < 0) mouseAngle += 360.0f;
  int hoveredSlice = -1;
  float angle = 0.0f;
  for (size_t i = 0; i < minutes.size(); ++i) {
    const float a0 = i == 0 ? 0.0f : angle + (minutes[i] != 0 ? 2.0f : 0.0f);
    const float a1 = a0 + (sum > 0 ? static_cast<float>(minutes[i] / sum) * totalAngle : 0.0f);
    angle = a1;
    if (a1 - a0 <= 0.0f) continue;
    {
      // Fill as convex quads (PathFillConcave mis-triangulates thin arcs); no AA
      // so the quads leave no seams. The white outline below smooths the edges.
      const ImDrawFlags saved = dl->Flags;
      dl->Flags &= ~ImDrawFlags_AAFill;
      const int steps = std::max(2, static_cast<int>(std::ceil((a1 - a0) / 3.0f)));
      for (int k = 0; k < steps; ++k) {
        const float s0 = a0 + (a1 - a0) * k / steps, s1 = a0 + (a1 - a0) * (k + 1) / steps;
        dl->AddQuadFilled(polar(c, 90.0f, s0), polar(c, 90.0f, s1), polar(c, 50.0f, s1), polar(c, 50.0f, s0), chartPalette(i));
      }
      dl->Flags = saved;
    }
    sectorPath(dl, c, 50.0f, 90.0f, a0, a1);
    dl->PathStroke(IM_COL32_WHITE, 1.0f, ImDrawFlags_Closed);
    if (windowHovered && mr >= 50.0f && mr <= 90.0f && mouseAngle >= a0 && mouseAngle <= a1) hoveredSlice = static_cast<int>(i);
  }

  dl->PopClipRect();
  float ly = start.y + kHeight - 5.0f - legendH + 8.0f;
  for (const auto& [b, e] : rows) {
    float rowW = 0;
    for (size_t i = b; i < e; ++i) rowW += items[i].w + (i > b ? 16.0f : 0.0f);
    float x = start.x + (width - rowW) * 0.5f;
    for (size_t i = b; i < e; ++i) {
      dl->AddCircleFilled(ImVec2(x + 4.0f, ly + itemH * 0.5f), 4.0f, chartPalette(i), 16);
      x += 14.0f;
      if (items[i].icon) {
        const ImVec2 ip(x, ly + (itemH - 14.0f) * 0.5f);
        if (o.ticks == ChartTicks::Language)
          drawLanguageIcon(dl, ip, shown[i].key, 14.0f);
        else
          drawImage(dl, *items[i].tex, ip, ImVec2(ip.x + 14, ip.y + 14), ImageFit::Contain, 3.0f);
        x += 20.0f;
      }
      drawText(dl, ImVec2(x, ly), shown[i].label, TextStyle{12.0f, 400, t.textSecondary});
      x += items[i].w - (14.0f + (items[i].icon ? 20.0f : 0.0f)) + 16.0f;
    }
    ly += itemH + 10.0f;
  }

  const ImRect bb(start, ImVec2(start.x + width, start.y + kHeight));
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, window->GetID(idStr));
  std::optional<std::string> clicked;
  if (hoveredSlice >= 0) {
    const ChartEntry& e = shown[static_cast<size_t>(hoveredSlice)];
    const bool generic = o.ticks != ChartTicks::Language;
    chartTooltip("", generic ? e.label : "Time", formatMinutes(minutes[static_cast<size_t>(hoveredSlice)]),
                 chartPalette(static_cast<size_t>(hoveredSlice)));
    if (o.selectable) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = e.key;
    }
  }
  return clicked;
}

}  // namespace

std::optional<std::string> statsChart(const char* idStr, const std::vector<ChartEntry>& entries, const ChartOptions& o) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return std::nullopt;
  const Tokens& t = tokens();
  std::vector<ChartEntry> shown(entries.begin(), entries.begin() + static_cast<long>(std::min(o.limit, entries.size())));
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 start = window->DC.CursorPos;
  if (shown.empty()) {
    // .stats-chart--empty: 240px, centred, 13px tertiary.
    const ImRect bb(start, ImVec2(start.x + width, start.y + 240.0f));
    ImGui::ItemSize(bb);
    ImGui::ItemAdd(bb, 0);
    const std::string msg = "No data in this range yet.";
    const float w = textSize(msg, 13.0f).x;
    drawText(window->DrawList, ImVec2(start.x + (width - w) * 0.5f, start.y + (240.0f - 19.5f) * 0.5f), msg,
             TextStyle{13.0f, 400, t.textTertiary});
    return std::nullopt;
  }
  std::vector<double> minutes;
  for (const ChartEntry& e : shown) minutes.push_back(std::floor(static_cast<double>(e.ms) / 60000.0 + 0.5));
  if (o.view == ChartView::Pie) return pieChart(idStr, shown, minutes, o);

  // <ResponsiveContainer height={300|260}><BarChart margin={{bottom: 48|24}}>
  //   <XAxis height={92|50}/> <YAxis width={56}/>
  const bool language = o.ticks == ChartTicks::Language;
  const float height = language ? 260.0f : 300.0f;
  const float marginBottom = language ? 24.0f : 48.0f;
  const float xAxisH = language ? 50.0f : 92.0f;
  constexpr float kYAxisW = 56.0f, kTop = 6.0f;
  const ImU32 axisCol = hex("#666666");
  const float x0 = start.x + kYAxisW, x1 = start.x + width;
  const float yTop = start.y + kTop, yBottom = start.y + height - marginBottom - xAxisH;
  ImDrawList* dl = window->DrawList;

  double maxMin = 0;
  for (double m : minutes) maxMin = std::max(maxMin, m);
  const std::vector<double> ticks = niceTicks(maxMin);
  const double domainMax = ticks.back() > 0 ? ticks.back() : 1.0;
  auto yOf = [&](double v) { return static_cast<float>(yBottom - (yBottom - yTop) * (v / domainMax)); };

  // Hover band under the bars (recharts' Tooltip cursor).
  const size_t n = shown.size();
  const float band = (x1 - x0) / static_cast<float>(n);
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const bool windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) || ImGui::IsWindowHovered();
  int hoveredBand = -1;
  if (windowHovered && mouse.x >= x0 && mouse.x < x1 && mouse.y >= yTop && mouse.y <= yBottom)
    hoveredBand = std::clamp(static_cast<int>((mouse.x - x0) / band), 0, static_cast<int>(n) - 1);
  if (hoveredBand >= 0)
    dl->AddRectFilled(ImVec2(x0 + band * hoveredBand, yTop), ImVec2(x0 + band * (hoveredBand + 1), yBottom), hex("#cccccc"));

  // <CartesianGrid strokeDasharray="3 3" vertical={false}/> and the Y axis.
  for (double tv : ticks) {
    const float y = std::round(yOf(tv)) + 0.5f;
    dashedHLine(dl, x0, x1, y, t.border);
    dl->AddLine(ImVec2(x0 - 6.0f, y), ImVec2(x0, y), axisCol);
    const std::string label = formatMinutes(tv);
    const float lw = textSize(label, 11.0f).x;
    drawText(dl, ImVec2(x0 - 8.0f - lw, y - 11.0f * 1.5f * 0.5f), label, TextStyle{11.0f, 400, axisCol});
  }
  dl->AddLine(ImVec2(x0 - 0.5f, yTop), ImVec2(x0 - 0.5f, yBottom), axisCol);

  // Bars: fill #6366f1, radius [4,4,0,0], barCategoryGap 10%.
  std::optional<std::string> clicked;
  int hoveredBar = -1;
  for (size_t i = 0; i < n; ++i) {
    const float bx0 = x0 + band * i + band * 0.1f, bx1 = x0 + band * (i + 1) - band * 0.1f;
    const float by = yOf(minutes[i]);
    if (yBottom - by > 0.5f) {
      dl->AddRectFilled(ImVec2(bx0, by), ImVec2(bx1, yBottom), hex("#6366f1"), std::min(4.0f, (yBottom - by) * 0.5f),
                        ImDrawFlags_RoundTop);
      if (windowHovered && ImRect(ImVec2(bx0, by), ImVec2(bx1, yBottom)).Contains(mouse)) hoveredBar = static_cast<int>(i);
    }
  }
  // X axis line, tick marks and ticks.
  dl->AddLine(ImVec2(x0, yBottom + 0.5f), ImVec2(x1, yBottom + 0.5f), axisCol);
  for (size_t i = 0; i < n; ++i) {
    const float cx = std::round(x0 + band * (i + 0.5f)) + 0.5f;
    dl->AddLine(ImVec2(cx, yBottom), ImVec2(cx, yBottom + 6.0f), axisCol);
    const float ty = yBottom + 8.0f;  // tickSize 6 + tickMargin 2
    const ChartEntry& e = shown[i];
    if (language) {
      // foreignObject 72x46: column, centred, padding-top 6, gap 4: icon 16, label 10.5px (max 70px).
      drawLanguageIcon(dl, ImVec2(cx - 8.0f, ty + 6.0f), e.key, 16.0f);
      const std::string l = ellipsize(e.label, 70.0f, 10.5f, 400);
      const float lw = textSize(l, 10.5f).x;
      drawText(dl, ImVec2(cx - lw * 0.5f, ty + 6.0f + 16.0f + 4.0f), l, TextStyle{10.5f, 400, t.textSecondary});
      continue;
    }
    const bool icons = o.ticks == ChartTicks::AppIcons;
    if (icons) {
      if (auto tex = appIconTexture(e.appPath))
        drawImage(dl, *tex, ImVec2(cx - 9.0f, ty + 2.0f), ImVec2(cx + 9.0f, ty + 20.0f), ImageFit::Contain);
      else
        dl->AddCircleFilled(ImVec2(cx, ty + 11.0f), 4.0f, t.textTertiary, 16);
    }
    // <text transform="rotate(-32)" x={-8} y={icons ? 34 : 14} textAnchor="end">
    const float lx = -8.0f, lyy = icons ? 34.0f : 14.0f;
    const float a = -32.0f * kPi / 180.0f;
    const ImVec2 anchor(cx + lx * std::cos(a) - lyy * std::sin(a), ty + lx * std::sin(a) + lyy * std::cos(a));
    drawRotatedText(dl, anchor, truncateLabel(e.label), 11.0f, t.textSecondary, -32.0f);
  }

  const ImRect bb(start, ImVec2(start.x + width, start.y + height));
  ImGui::ItemSize(bb);
  ImGui::ItemAdd(bb, window->GetID(idStr));
  if (hoveredBand >= 0) {
    chartTooltip(shown[static_cast<size_t>(hoveredBand)].label, "Time", formatMinutes(minutes[static_cast<size_t>(hoveredBand)]),
                 hex("#6366f1"));
    requestRedraw();
  }
  if (hoveredBar >= 0 && o.selectable) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = shown[static_cast<size_t>(hoveredBar)].key;
  }
  return clicked;
}

// ---- DetailPanel ---------------------------------------------------------------------------------------------------

void drawDetailBadge(ImDrawList* dl, ImVec2 pos) {
  const Tokens& t = tokens();
  dl->AddRectFilled(pos, ImVec2(pos.x + 32, pos.y + 32), t.surfaceSunken, t.radiusSm);
  dl->AddRect(pos, ImVec2(pos.x + 32, pos.y + 32), t.border, t.radiusSm);
}

void detailNote(const std::string& note) {
  gap(8);
  text(note, TextStyle{11.5f, 400, tokens().textTertiary, 1.45f, true});
}

void detailSectionTitle(const std::string& title) {
  text(title, TextStyle{13.0f, 650, tokens().textPrimary});
  gap(10);
}

void detailPanel(AppDetailRange* range, const TimeDetail* detail, const std::function<void(ImDrawList*, ImVec2)>& leading,
                 const std::function<void()>& children) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const Tokens& t = tokens();
  const float avail = ImGui::GetContentRegionAvail().x;
  ImDrawList* dl = window->DrawList;
  static const std::pair<AppDetailRange, const char*> kRanges[] = {{AppDetailRange::Today, "Today"},
                                                                   {AppDetailRange::Week, "Week"},
                                                                   {AppDetailRange::Month, "Month"},
                                                                   {AppDetailRange::Year, "Year"},
                                                                   {AppDetailRange::All, "All time"}};
  // .detail-panel__top: leading | ranges (margin-left auto).
  const ImVec2 top = window->DC.CursorPos;
  const float optH = 12.5f * 1.5f + 12.0f;
  const float tabsH = optH + 8.0f;
  float tabsW = 8.0f;
  for (size_t i = 0; i < 5; ++i) tabsW += textSize(kRanges[i].second, 12.5f, 600).x + 24.0f + (i ? 4.0f : 0.0f);
  const float rowH = std::max(32.0f, tabsH);
  if (leading) leading(dl, ImVec2(top.x, top.y + (rowH - 32.0f) * 0.5f));
  const ImVec2 tabs(top.x + avail - tabsW, top.y + (rowH - tabsH) * 0.5f);
  dl->AddRectFilled(tabs, ImVec2(tabs.x + tabsW, tabs.y + tabsH), t.surfaceSunken, 10.0f);
  float x = tabs.x + 4.0f;
  ImGui::PushID("##detail-ranges");
  for (size_t i = 0; i < 5; ++i) {
    const float w = textSize(kRanges[i].second, 12.5f, 600).x + 24.0f;
    const ImRect bb(ImVec2(x, tabs.y + 4.0f), ImVec2(x + w, tabs.y + 4.0f + optH));
    ImGui::SetCursorScreenPos(bb.Min);
    bool hovered = false;
    if (hitBox(bb, ImGui::GetID(static_cast<int>(i)), &hovered)) {
      *range = kRanges[i].first;
      requestRedraw();
    }
    const bool active = *range == kRanges[i].first;
    if (active) {
      drawShadow(dl, bb.Min, bb.Max, 7.0f, t.shadowSm);
      dl->AddRectFilled(bb.Min, bb.Max, t.surface, 7.0f);
    }
    drawText(dl, ImVec2(bb.Min.x + 12.0f, bb.Min.y + 6.0f), kRanges[i].second,
             TextStyle{12.5f, 600, active ? t.textPrimary : t.textSecondary});
    x += w + 4.0f;
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(top);
  ImGui::Dummy(ImVec2(avail, rowH));
  gap(20);

  // .detail-panel__tiles: three columns, gap 12.
  static const char* kWindowLabel[] = {"today", "this week", "this month", "this year", "all time"};
  const std::string tiles[3][2] = {
      {formatDuration(detail ? static_cast<double>(detail->windowMs) : 0),
       std::string("Tracked ") + kWindowLabel[static_cast<int>(*range)]},
      {formatDuration(detail ? std::round(detail->averageMs) : 0),
       "Average per " + (detail && !detail->averageUnit.empty() ? detail->averageUnit : std::string("day"))},
      {formatDuration(detail ? static_cast<double>(detail->totalMs) : 0), "Total (all time)"}};
  const ImVec2 tp = window->DC.CursorPos;
  const float tileW = (avail - 24.0f) / 3.0f;
  const float tileH = 14.0f * 2 + 20.0f * 1.5f + 3.0f + 12.0f * 1.5f + 2.0f;
  for (int i = 0; i < 3; ++i) {
    const ImVec2 mn(tp.x + i * (tileW + 12.0f), tp.y);
    const ImVec2 mx(mn.x + tileW, mn.y + tileH);
    dl->AddRectFilled(mn, mx, t.surfaceSunken, 12.0f);
    dl->AddRect(mn, mx, t.border, 12.0f);
    drawText(dl, ImVec2(mn.x + 17.0f, mn.y + 15.0f), tiles[i][0], TextStyle{20.0f, 700, t.textPrimary});
    drawText(dl, ImVec2(mn.x + 17.0f, mn.y + 15.0f + 30.0f + 3.0f), tiles[i][1], TextStyle{12.0f, 400, t.textTertiary});
  }
  ImGui::Dummy(ImVec2(avail, tileH));
  gap(20);

  detailSectionTitle(detail && !detail->breakdownTitle.empty() ? detail->breakdownTitle : "Breakdown");
  beginCard("##breakdown");
  // 40 bars covers the widest bucket count (30 days) without truncating.
  ChartOptions co;
  co.limit = 40;
  co.ticks = ChartTicks::Plain;
  statsChart("##breakdown-chart", chartEntries(detail ? detail->breakdown : std::vector<AppDetailBucket>{}), co);
  endCard();
  if (children) {
    gap(20);
    children();
  }
}

}  // namespace shiba::ui::stats
