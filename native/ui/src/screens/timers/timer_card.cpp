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

// .timer-card__info: padding 14px 16px 16px; name (subheading) over an optional
// description (caption), 3px apart.
constexpr float kInfoPadTop = 14.0f, kInfoPadX = 16.0f, kInfoPadBottom = 16.0f;
constexpr float kDescGap = 3.0f;

float nameLine() { return lineBox(tokens().type.subheading); }
float descLine() { return lineBox(tokens().type.caption); }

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

// .timer-card__pin / .timer-card__edit: 28px round chips over the cover image.
// They sit on a photo, not on glass, so they keep a dark translucent fill (an
// image scrim, like the cover fade) with a white icon; pinned = accent fill.
bool overlayButton(const char* id, ImVec2 min, IconId icon, float opacity, bool active) {
  const ImRect bb(min, ImVec2(min.x + 28, min.y + 28));
  const Press p = pressable(id, bb);
  const Tokens& t = tokens();
  const bool shown = opacity > 0.001f || p.hovered;
  const float a = p.hovered ? 1.0f : opacity;  // :focus-visible / hover shows it
  const float hoverT = tween(ImGui::GetID(id) + 7, p.hovered ? 1.0f : 0.0f, 140);
  if (shown) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (active) {
      fillAccentSheen(dl, bb.Min, bb.Max, 14.0f, a);
      if (hoverT > 0) dl->AddCircleFilled(bb.GetCenter(), 14.0f, setAlpha(IM_COL32_WHITE, 0.10f * hoverT * a), 32);
    } else {
      dl->AddCircleFilled(bb.GetCenter(), 14.0f, setAlpha(IM_COL32_BLACK, (0.38f + 0.2f * hoverT) * a), 32);
      dl->AddCircle(bb.GetCenter(), 13.5f, setAlpha(IM_COL32_WHITE, 0.18f * a), 32, 1.0f);
    }
    drawIcon(dl, icon, ImVec2(bb.Min.x + 7, bb.Min.y + 7), 14.0f, withAlpha(active ? t.accentContrast : IM_COL32_WHITE, a));
  }
  if (p.hovered) tooltip(active ? "Unpin from overlay" : (icon == IconId::Pin ? "Pin to overlay" : "Edit timer"));
  return p.pressed;
}

}  // namespace

float timerCardHeight(const Timer& timer, float width) {
  const float inner = width - 2.0f;
  return std::round(2.0f + inner * 10.0f / 16.0f + kInfoPadTop + nameLine() +
                    (timer.description.empty() ? 0.0f : kDescGap + descLine()) + kInfoPadBottom);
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

  // Glass card; hover lifts 2px with a deeper shadow and an accent-tinted border (160ms).
  const float r = t.radiusLg;
  const float lift = std::round(tween(cid, hovered ? -2.0f : 0.0f, 180, Ease::Ease));
  const float hoverT = tween(cid + 1, hovered ? 1.0f : 0.0f, 160, Ease::Ease);
  const ImVec2 min(pos.x, pos.y + lift), max(pos.x + width, pos.y + height + lift);
  GlassStyle gs;
  gs.rounding = r;
  gs.elevation = hoverT;
  glassPanel(dl, min, max, gs);

  // Cover: 16 / 10, image (or the shiba clock) + bottom fade + live clock.
  const float inner = width - 2.0f;
  const ImVec2 cmin(min.x + 1, min.y + 1), cmax(min.x + 1 + inner, std::round(min.y + 1 + inner * 10.0f / 16.0f));
  const float cr = r - 1.0f;  // concentric with the card's outer radius
  dl->AddRectFilled(cmin, cmax, t.fillSubtle, cr, ImDrawFlags_RoundTop);
  if (auto tex = timerCover(timer.imagePath)) drawCover(dl, *tex, cmin, cmax, cr, ImDrawFlags_RoundTop);
  // Image scrim so the white clock reads on any photo: linear-gradient(to top, rgba(0,0,0,.6), transparent 60%).
  const GradientStop fade[] = {{setAlpha(IM_COL32_BLACK, 0.6f), 0.0f}, {setAlpha(IM_COL32_BLACK, 0.0f), 0.6f}, {setAlpha(IM_COL32_BLACK, 0.0f), 1.0f}};
  drawLinearGradient(dl, cmin, cmax, 0.0f, fade);
  // Hairline between the photo and the info area.
  dl->AddLine(ImVec2(cmin.x, cmax.y - 0.5f), ImVec2(cmax.x, cmax.y - 0.5f), t.hairline);

  const bool running = timer.runningSince.has_value();
  const ClockParts clock = formatClock(static_cast<double>(core::currentElapsedMs(timer, now)));
  const std::string clockText = clock.hh + ":" + clock.mm + ":" + clock.ss;
  {
    // .timer-card__clock: left 14px, bottom 10px, tabular, white over the image scrim.
    TextStyle cs = t.type.statSmall;
    cs.weight = 700;
    const float lineH = lineBox(cs);
    float x = cmin.x + 14.0f;
    const float y = std::round(cmax.y - 10.0f - lineH);
    if (running) {
      // Live dot: success green with a soft halo (reads on photos better than the accent).
      const ImVec2 c(x + 3.5f, y + lineH * 0.5f);
      dl->AddCircleFilled(c, 3.5f + 3.0f, setAlpha(t.success, 0.35f), 24);
      dl->AddCircleFilled(c, 3.5f, t.success, 24);
      x += 7.0f + 6.0f;
    }
    // Soft text-shadow: a few offset copies under the text.
    TextStyle shadowStyle = cs;
    shadowStyle.color = setAlpha(IM_COL32_BLACK, 0.22f);
    for (const ImVec2 o : {ImVec2(0, 1), ImVec2(0, 2), ImVec2(1, 1), ImVec2(-1, 1)})
      drawText(dl, ImVec2(x + o.x, y + o.y), clockText, shadowStyle);
    cs.color = IM_COL32_WHITE;
    drawText(dl, ImVec2(x, y), clockText, cs);
  }

  // .timer-card__info: padding 14px 16px 16px.
  const float textW = inner - 2 * kInfoPadX;
  float ty = cmax.y + kInfoPadTop;
  drawText(dl, ImVec2(cmin.x + kInfoPadX, ty), ellipsize(timer.name, textW, t.type.subheading), t.type.subheading);
  ty += nameLine();
  if (!timer.description.empty()) {
    ty += kDescGap;
    TextStyle ds = t.type.caption;
    ds.color = t.textSecondary;
    drawText(dl, ImVec2(cmin.x + kInfoPadX, ty), ellipsize(timer.description, textW, ds), ds);
  }

  // Hover: the hairline border turns accent (and a faint focus ring hugs the card).
  if (hoverT > 0) {
    dl->AddRect(min, max, withAlpha(setAlpha(t.accentText, 0.45f), hoverT), r, 1.0f);
    drawRing(dl, min, max, r, 3.0f, withAlpha(t.focusRing, 0.6f * hoverT));
  }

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
