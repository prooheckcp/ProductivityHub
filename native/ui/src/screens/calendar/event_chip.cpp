// Port of features/calendar/EventChip.tsx + EventChip.css: one event (or alarm
// ring, or task deadline) as a clickable chip, or as a solid block in the time
// grid. The colour comes from the item (calendar colours are user data).
#include <algorithm>
#include <cmath>
#include <string>

#include "calendar_format.hpp"
#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"

namespace shiba::ui::calendar {
namespace {

using core::calgrid::CalendarItemSource;

std::string chipTitle(const CalendarItem& item) {
  const bool isAlarm = item.source == CalendarItemSource::Alarm;
  const bool isTask = item.source == CalendarItemSource::Task;
  std::string s = item.location.empty() ? item.title : item.title + " — " + item.location;
  if (isAlarm) s += " (alarm)";
  if (isTask) s += std::string(" (task deadline") + (item.done ? ", done" : "") + ")";
  if (item.pendingSync) s += " · not yet synced";
  return s;
}

// Title text with the done styling (opacity .6, line-through).
void drawTitle(ImDrawList* dl, ImVec2 pos, const std::string& s, TextStyle ts, bool done) {
  if (done) ts.opacity = 0.6f;
  const float w = drawText(dl, pos, s, ts);
  if (done && w > 0) {
    const float y = std::round(pos.y + ts.size * ts.lineHeight * 0.5f + 0.5f);
    dl->AddLine(ImVec2(pos.x, y), ImVec2(pos.x + w, y), withAlpha(ts.color ? ts.color : tokens().textPrimary, 0.6f), 1.0f);
  }
}

}  // namespace

bool eventChip(const CalendarItem& item, const ImRect& r, ChipVariant variant, EventDrag* drag) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const bool isAlarm = item.source == CalendarItemSource::Alarm;
  const bool isTask = item.source == CalendarItemSource::Task;
  const bool draggable = drag != nullptr && !item.readOnly && item.eventId.has_value();
  const ImU32 color = colorOf(item.colorHex);

  ImGui::PushID(item.key.c_str());
  const Hit hit = hitRect("##chip", r);
  ImGui::PopID();
  if (hit.activated && draggable) drag->onPointerDown(item);
  if (hit.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const std::string title = chipTitle(item);
  if (hit.hovered && !(drag && drag->dragging())) tooltip(title.c_str());

  const float alpha = item.dragging ? 0.85f : 1.0f;
  const float radius = variant == ChipVariant::Block ? t.radiusXs : 5.0f;
  if (item.dragging) {
    drawShadow(dl, r.Min, r.Max, radius, t.glassShadowNear);
    drawShadow(dl, r.Min, r.Max, radius, t.glassShadowFar);
  }
  const ImU32 textCol = withAlpha(isAlarm ? t.textSecondary : t.textPrimary, alpha);
  const ImU32 tertiary = withAlpha(t.textSecondary, alpha);
  // Event colours are user data: a soft wash of the colour (stronger on dark
  // chrome, stronger on hover) with a solid 3px bar on the leading edge.
  const float hoverT = tween(ImGui::GetID(("##chip-hover" + item.key).c_str()), hit.hovered || item.dragging ? 1.0f : 0.0f,
                             120, Ease::Ease);
  const float washA = (t.dark ? 0.24f : 0.15f) + (t.dark ? 0.12f : 0.09f) * hoverT;
  // Blocks get a near-opaque glass base so hour lines don't show through the wash.
  if (variant == ChipVariant::Block) dl->AddRectFilled(r.Min, r.Max, withAlpha(t.glassTintRaised, alpha), radius);
  const std::string timeLabel = item.allDay ? std::string() : formatTimeCompact(item.startMs);

  dl->PushClipRect(r.Min, r.Max, true);
  if (variant == ChipVariant::Chip) {
    dl->AddRectFilled(r.Min, r.Max, withAlpha(setAlpha(color, washA * (item.allDay ? 1.0f : 0.75f)), alpha), radius);
    const float cy = (r.Min.y + r.Max.y) * 0.5f;
    float x = r.Min.x + 5.0f;
    const float right = r.Max.x - 5.0f;
    // leading bar (where the dot was)
    dl->AddRectFilled(ImVec2(r.Min.x + 3.0f, r.Min.y + 3.0f), ImVec2(r.Min.x + 6.0f, r.Max.y - 3.0f), withAlpha(color, alpha), 1.5f);
    x += 7.0f + 5.0f;
    if (isAlarm || isTask) {
      drawIcon(dl, isAlarm ? IconId::Alarm : IconId::Checklist, ImVec2(x, std::round(cy - 5.5f)), 11.0f, textCol);
      x += 11.0f + 5.0f;
    }
    // Trailing pieces, right to left.
    float tail = right;
    if (!timeLabel.empty()) {
      const float w = textWidth(timeLabel, 10.5f, 500);
      drawText(dl, ImVec2(tail - w, cy - 10.5f * 0.75f), timeLabel, TextStyle{10.5f, 500, tertiary, 1.5f});
      tail -= w + 5.0f;
    }
    if (item.pendingSync) {
      const float w = textWidth("↑", 11.0f, 700);
      drawText(dl, ImVec2(tail - w, cy - 11.0f * 0.75f), "↑", TextStyle{11.0f, 700, withAlpha(t.accentText, alpha), 1.5f});
      tail -= w + 5.0f;
    }
    if (item.recurring && !isAlarm) {
      drawIcon(dl, IconId::Repeat, ImVec2(tail - 10.0f, std::round(cy - 5.0f)), 10.0f, tertiary);
      tail -= 10.0f + 5.0f;
    }
    const float titleW = std::max(0.0f, tail - x);
    TextStyle ts{11.5f, 550, textCol, 1.5f};
    drawTitle(dl, ImVec2(x, cy - 11.5f * 0.75f), ellipsize(item.title, titleW, 11.5f, 550), ts, item.done);
  } else {
    // .event-chip--block: a soft wash of the event colour, a solid 3px leading
    // bar, and a hairline of the colour so stacked blocks stay distinct.
    dl->AddRectFilled(r.Min, r.Max, withAlpha(setAlpha(color, washA + 0.04f), alpha), radius);
    dl->AddRect(r.Min, r.Max, withAlpha(setAlpha(color, t.dark ? 0.40f : 0.32f), alpha), radius, 1.0f);
    dl->PushClipRect(r.Min, ImVec2(r.Min.x + 3.0f, r.Max.y), true);
    dl->AddRectFilled(r.Min, r.Max, withAlpha(color, alpha), radius, ImDrawFlags_RoundLeft);
    dl->PopClipRect();
    float y = r.Min.y + 3.0f;
    const float x = r.Min.x + 3.0f + 6.0f;
    const float w = std::max(1.0f, r.Max.x - 6.0f - x);
    if (isAlarm || isTask) {
      drawIcon(dl, isAlarm ? IconId::Alarm : IconId::Checklist, ImVec2(x, y), 11.0f, textCol);
      y += 11.0f + 1.0f;
    }
    TextStyle ts{11.5f, 550, textCol, 1.5f};
    for (const std::string& line : wrapLines(item.title, w, 11.5f, 550, 2)) {
      drawTitle(dl, ImVec2(x, y), line, ts, item.done);
      y += 11.5f * 1.5f;
    }
    y += 1.0f;
    if (item.recurring && !isAlarm) {
      drawIcon(dl, IconId::Repeat, ImVec2(x, y), 10.0f, tertiary);
      y += 10.0f + 1.0f;
    }
    if (item.pendingSync) {
      drawText(dl, ImVec2(x, y), "↑", TextStyle{11.0f, 700, withAlpha(t.accentText, alpha), 1.5f});
      y += 11.0f * 1.5f + 1.0f;
    }
    if (!timeLabel.empty()) drawText(dl, ImVec2(x, y), timeLabel, TextStyle{10.0f, 500, tertiary, 1.5f});
  }
  dl->PopClipRect();

  if (hit.pressed) return !(drag && drag->shouldSuppressClick());
  return false;
}

}  // namespace shiba::ui::calendar
