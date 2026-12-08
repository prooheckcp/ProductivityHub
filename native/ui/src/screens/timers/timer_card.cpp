// features/timers/TimerCard.tsx + TimerCard.css.
#include <algorithm>
#include <cmath>
#include <string>

#include "screens/timers/controls.hpp"
#include "screens/timers/timer_images.hpp"
#include "screens/timers/timers_state.hpp"
#include "screens/timers/timers_ui.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::timers {
namespace {

constexpr float kRadius = 20.0f;
constexpr float kInfoPadTop = 14.0f, kInfoPadX = 16.0f, kInfoPadBottom = 16.0f;
constexpr float kNameLine = 13.5f * 1.5f;
constexpr float kDescGap = 3.0f, kDescLine = 12.0f * 1.5f;

// object-fit: cover with only the top corners rounded (the card's overflow: hidden).
void drawCover(ImDrawList* dl, const Texture& tex, ImVec2 min, ImVec2 max, float rounding, ImDrawFlags flags) {
  ImVec2 uv0(0, 0), uv1(1, 1);
  const ImVec2 ts = tex.size();
  const float bw = max.x - min.x, bh = max.y - min.y;
  if (ts.x <= 0 || ts.y <= 0 || bw <= 0 || bh <= 0) return;
  const float boxAspect = bw / bh, texAspect = ts.x / ts.y;
  if (texAspect > boxAspect) {
    const float u = boxAspect / texAspect;
    uv0.x = (1 - u) / 2;
    uv1.x = 1 - uv0.x;
  } else {
    const float v = texAspect / boxAspect;
    uv0.y = (1 - v) / 2;
    uv1.y = 1 - uv0.y;
  }
  dl->AddImageRounded(tex.ref(), min, max, uv0, uv1, IM_COL32_WHITE, rounding, flags);
}

// .timer-card__pin / .timer-card__edit: 28px round, rgba(0,0,0,.4) (.6 on hover).
bool overlayButton(const char* id, ImVec2 min, IconId icon, float opacity, bool active) {
  const ImRect bb(min, ImVec2(min.x + 28, min.y + 28));
  const Press p = pressable(id, bb);
  const Tokens& t = tokens();
  const bool shown = opacity > 0.001f || p.hovered;
  const float a = p.hovered ? 1.0f : opacity;  // :focus-visible / hover shows it
  if (shown) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float hoverT = tween(ImGui::GetID(id) + 7, p.hovered ? 1.0f : 0.0f, 120);
    ImU32 bg = active ? t.accent : rgba(0, 0, 0, 0.4f + 0.2f * hoverT);
    dl->AddCircleFilled(bb.GetCenter(), 14.0f, withAlpha(bg, a), 32);
    drawIcon(dl, icon, ImVec2(bb.Min.x + 7, bb.Min.y + 7), 14.0f, withAlpha(active ? t.accentContrast : IM_COL32_WHITE, a));
  }
  if (p.hovered) tooltip(active ? "Unpin from overlay" : (icon == IconId::Pin ? "Pin to overlay" : "Edit timer"));
  return p.pressed;
}

}  // namespace

float timerCardHeight(const Timer& timer, float width) {
  const float inner = width - 2.0f;
  return 2.0f + inner * 10.0f / 16.0f + kInfoPadTop + kNameLine + (timer.description.empty() ? 0.0f : kDescGap + kDescLine) +
         kInfoPadBottom;
}

int msUntilNextSecond(const Timer& timer, TimeMs now) {
  if (!timer.runningSince) return -1;
  const int64_t elapsed = core::currentElapsedMs(timer, now);
  return static_cast<int>(1000 - (elapsed % 1000));
}

CardAction timerCard(const Timer& timer, TimeMs now, ImVec2 pos, float width, float height, bool hovered) {
  CardAction action = CardAction::None;
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::PushID(timer.id.c_str());
  const ImGuiID cid = ImGui::GetID("##card");

  // :hover: translateY(-5px) (200ms spring), accent border + 3px ring + shadow-md (220ms).
  const float lift = tween(cid, hovered ? -5.0f : 0.0f, 200, Ease::Spring);
  const float hoverT = tween(cid + 1, hovered ? 1.0f : 0.0f, 220, Ease::Ease);
  const ImVec2 min(pos.x, pos.y + lift), max(pos.x + width, pos.y + height + lift);

  drawShadow(dl, min, max, kRadius, t.shadowSm);
  if (hoverT > 0) {
    Shadow md = t.shadowMd;
    md.color = withAlpha(md.color, hoverT);
    drawShadow(dl, min, max, kRadius, md);
    drawRing(dl, min, max, kRadius, 3.0f, withAlpha(t.accent, 0.22f * hoverT));
  }
  dl->AddRectFilled(min, max, t.surface, kRadius);

  // Cover: 16 / 10, image (or the shiba clock) + bottom fade + live clock.
  const float inner = width - 2.0f;
  const ImVec2 cmin(min.x + 1, min.y + 1), cmax(min.x + 1 + inner, min.y + 1 + inner * 10.0f / 16.0f);
  dl->AddRectFilled(cmin, cmax, t.surfaceHover, kRadius - 1, ImDrawFlags_RoundTop);
  if (auto tex = timerCover(timer.imagePath)) drawCover(dl, *tex, cmin, cmax, kRadius - 1, ImDrawFlags_RoundTop);
  // linear-gradient(to top, rgba(0,0,0,.65), transparent 60%)
  const GradientStop fade[] = {{rgba(0, 0, 0, 0.65f), 0.0f}, {rgba(0, 0, 0, 0.0f), 0.6f}, {rgba(0, 0, 0, 0.0f), 1.0f}};
  drawLinearGradient(dl, cmin, cmax, 0.0f, fade);

  const bool running = timer.runningSince.has_value();
  const ClockParts clock = formatClock(static_cast<double>(core::currentElapsedMs(timer, now)));
  const std::string clockText = clock.hh + ":" + clock.mm + ":" + clock.ss;
  {
    // .timer-card__clock: left 14px, bottom 10px, 16px / 700, white, text-shadow 0 1px 4px rgba(0,0,0,.5).
    const float lineH = 16.0f * 1.5f;
    float x = cmin.x + 14.0f;
    const float y = cmax.y - 10.0f - lineH;
    if (running) {
      const ImVec2 c(x + 3.5f, y + lineH * 0.5f);
      dl->AddCircleFilled(c, 3.5f + 3.0f, withAlpha(t.accent, 0.35f), 24);
      dl->AddCircleFilled(c, 3.5f, t.accent, 24);
      x += 7.0f + 6.0f;
    }
    TextStyle shadowStyle{16.0f, 700, rgba(0, 0, 0, 0.22f), 1.5f};
    // Soft text-shadow: a few offset copies under the text.
    for (const ImVec2 o : {ImVec2(0, 1), ImVec2(0, 2), ImVec2(1, 1), ImVec2(-1, 1)})
      drawTabular(dl, ImVec2(x + o.x, y + o.y), clockText, shadowStyle);
    drawTabular(dl, ImVec2(x, y), clockText, TextStyle{16.0f, 700, IM_COL32_WHITE, 1.5f});
  }

  // .timer-card__info: padding 14px 16px 16px.
  const float textW = inner - 2 * kInfoPadX;
  float ty = cmax.y + kInfoPadTop;
  drawText(dl, ImVec2(cmin.x + kInfoPadX, ty), ellipsize(timer.name, textW, 13.5f, 600),
           TextStyle{13.5f, 600, t.textPrimary, 1.5f});
  ty += kNameLine;
  if (!timer.description.empty()) {
    ty += kDescGap;
    drawText(dl, ImVec2(cmin.x + kInfoPadX, ty), ellipsize(timer.description, textW, 12.0f, 400),
             TextStyle{12.0f, 400, t.textTertiary, 1.5f});
  }

  // Border: color-mix(surface 75%, black) -> accent 65% on hover.
  dl->AddRect(min, max, mix(withAlpha(t.accent, 0.65f), t.cardBorder, hoverT), kRadius, 1.0f);

  // Body button first (overlappable), the two overlay buttons on top.
  const Press body = pressable("##body", ImRect(min, max), false, true);
  if (body.pressed) action = CardAction::Open;

  const std::string pinKey = "t:" + timer.id;
  const bool pinned = isOverlayPinned(pinKey);
  const float showT = tween(cid + 2, (hovered || pinned) ? 1.0f : 0.0f, 120);
  if (overlayButton("##pin", ImVec2(min.x + 10, min.y + 10), IconId::Pin, showT, pinned)) toggleOverlayPin(pinKey);
  const float editT = tween(cid + 3, hovered ? 1.0f : 0.0f, 120);
  if (overlayButton("##edit", ImVec2(max.x - 10 - 28, min.y + 10), IconId::Settings, editT, false)) action = CardAction::Edit;

  ImGui::PopID();
  return action;
}

}  // namespace shiba::ui::timers
