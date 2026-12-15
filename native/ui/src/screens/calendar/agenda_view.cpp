// Port of features/calendar/AgendaView.tsx + AgendaView.css.
#include <algorithm>
#include <cmath>
#include <string>

#include "calendar_format.hpp"
#include "calendar_views.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/empty_state.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;
using core::calgrid::CalendarItemSource;

// .agenda-view__heading: padding 8px 0 6px, 12px text, 1px border-bottom.
constexpr float kHeadingH = 8.0f + 12.0f * 1.5f + 6.0f + 1.0f;

float rowHeight(const CalendarItem& item) {
  float body = 13.0f * 1.5f;
  if (!item.location.empty()) body += 1.0f + 11.5f * 1.5f;
  return 14.0f + std::max({body, 20.0f, 12.0f * 1.5f});
}

float tagWidth(const char* label) { return textWidth(label, 10.5f, 650) + 14.0f + 2.0f; }

}  // namespace

void agendaView(const ImRect& box, const std::vector<DayData>& days, const ViewActions& actions) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawPanel(dl, box);
  const TimeMs now = core::nowMs();
  // Empty days are skipped entirely — a schedule list is about what's on, not
  // about showing thirty rows of "nothing".
  std::vector<const DayData*> populated;
  for (const DayData& d : days)
    if (!d.items.empty()) populated.push_back(&d);

  const ImRect inner(ImVec2(box.Min.x + 1, box.Min.y + 1), ImVec2(box.Max.x - 1, box.Max.y - 1));
  ImGui::PushID("##agenda");
  if (populated.empty()) {
    // display: grid; place-items: center
    const float w = std::min(368.0f, inner.GetWidth());
    const float h = 56.0f * 2 + 14.5f * 1.5f + 6.0f + 13.0f * 1.5f * 2;
    ImGui::SetCursorScreenPos(ImVec2(std::round(inner.GetCenter().x - w * 0.5f), std::round(inner.GetCenter().y - h * 0.5f)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##empty", ImVec2(w, h + 4.0f), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    emptyState("Nothing scheduled", "There are no events or alarms in the next 30 days.");
    ImGui::EndChild();
    ImGui::PopID();
    return;
  }

  ImGui::SetCursorScreenPos(inner.Min);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::BeginChild("##scroll", inner.GetSize(), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar();
  {
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float fullW = ImGui::GetContentRegionAvail().x;
    // padding: 4px 14px 14px
    const float left = origin.x + 14.0f;
    const float width = fullW - 28.0f;
    const float viewTop = ImGui::GetWindowPos().y;
    float y = origin.y + 4.0f;

    struct Heading {
      std::string text;
      bool today;
      float naturalY;
      float sectionBottom;
    };
    std::vector<Heading> headings;
    for (size_t s = 0; s < populated.size(); ++s) {
      const DayData& day = *populated[s];
      y += 12.0f;  // .agenda-view__day padding-top
      Heading hd{formatDayHeading(day.dayStartMs, now), cg::isToday(day.dayStartMs, now), y, 0};
      y += kHeadingH + 4.0f;
      ImGui::PushID(static_cast<int>(s));
      for (size_t i = 0; i < day.items.size(); ++i) {
        const CalendarItem& item = day.items[i];
        const float rh = rowHeight(item);
        // margin: 0 -6px
        const ImRect row(ImVec2(left - 6.0f, y), ImVec2(left + width + 6.0f, y + rh));
        ImGui::PushID(static_cast<int>(i));
        const Hit h = hitRect("##row", row);
        ImGui::PopID();
        const float hovT = tween(ImGui::GetID(("##agenda-hover" + item.key).c_str()), h.hovered ? 1.0f : 0.0f, 120, Ease::Ease);
        if (hovT > 0.01f) cdl->AddRectFilled(row.Min, row.Max, withAlpha(t.fillHover, hovT), t.radiusMd);
        if (h.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (h.pressed && actions.onSelectItem) actions.onSelectItem(item);

        const bool whole = cg::spansWholeDay(item, day.dayStartMs);
        const bool isAlarm = item.source == CalendarItemSource::Alarm;
        const float cy = row.GetCenter().y;
        float x = row.Min.x + 6.0f;
        TextStyle tms{12.0f, 600, t.textSecondary, 1.5f};
        tms.tabular = true;
        drawText(cdl, ImVec2(x, cy - 9.0f), whole ? "All day" : formatTime(item.startMs), tms);
        x += 74.0f + 10.0f;
        // Colour bar: 3px, stretched to the row's content height.
        cdl->AddRectFilled(ImVec2(x, row.Min.y + 7.0f), ImVec2(x + 3.0f, row.Max.y - 7.0f), colorOf(item.colorHex), 999.0f);
        x += 3.0f + 10.0f;

        // Trailing pieces, right to left.
        float tail = row.Max.x - 6.0f;
        auto tag = [&](const char* label, bool pending) {
          const float w = tagWidth(label);
          const ImVec2 mn(tail - w, cy - (10.5f * 1.5f + 4.0f + 2.0f) * 0.5f);
          const ImVec2 mx(tail, mn.y + 10.5f * 1.5f + 4.0f + 2.0f);
          // badge recipe: tinted fill + tone text
          cdl->AddRectFilled(mn, mx, pending ? t.accentSoft : t.fillSubtle, t.radiusXs);
          drawText(cdl, ImVec2(mn.x + 8.0f, mn.y + 3.0f), label,
                   TextStyle{10.5f, 650, pending ? t.accentText : t.textSecondary, 1.5f});
          tail -= w + 10.0f;
        };
        if (item.pendingSync) tag("Not synced", true);
        if (isAlarm) tag("Alarm", false);
        if (!whole && !isAlarm) {
          const std::string until = "until " + formatTime(item.endMs);
          const float w = textWidth(until, 11.5f, 400);
          drawText(cdl, ImVec2(tail - w, cy - 11.5f * 0.75f), until, TextStyle{11.5f, 400, t.textTertiary, 1.5f});
          tail -= w + 10.0f;
        }

        // Body: title (with alarm / repeat icons) and location.
        const float bodyW = std::max(0.0f, tail - x);
        const float bodyH = 13.0f * 1.5f + (item.location.empty() ? 0.0f : 1.0f + 11.5f * 1.5f);
        float by = cy - bodyH * 0.5f;
        float tx = x;
        cdl->PushClipRect(ImVec2(x, row.Min.y), ImVec2(x + bodyW, row.Max.y), true);
        if (isAlarm) {
          drawIcon(cdl, IconId::Alarm, ImVec2(tx, std::round(by + 13.0f * 0.75f - 6.0f)), 12.0f, t.textPrimary);
          tx += 12.0f + 6.0f;
        }
        const bool repeat = item.recurring && !isAlarm;
        const float titleMax = std::max(0.0f, x + bodyW - tx - (repeat ? 11.0f + 6.0f : 0.0f));
        const std::string title = ellipsize(item.title, titleMax, 13.0f, 600);
        tx += drawText(cdl, ImVec2(tx, by), title, TextStyle{13.0f, 600, t.textPrimary, 1.5f});
        if (repeat) drawIcon(cdl, IconId::Repeat, ImVec2(tx + 6.0f, std::round(by + 13.0f * 0.75f - 5.5f)), 11.0f, t.textTertiary);
        if (!item.location.empty()) {
          by += 13.0f * 1.5f + 1.0f;
          drawText(cdl, ImVec2(x, by), ellipsize(item.location, bodyW, 11.5f, 400),
                   TextStyle{11.5f, 400, t.textSecondary, 1.5f});
        }
        cdl->PopClipRect();
        y += rh + 1.0f;
      }
      ImGui::PopID();
      y -= 1.0f;
      hd.sectionBottom = y;
      headings.push_back(std::move(hd));
    }
    y += 14.0f;  // bottom padding

    // Sticky headings, drawn over the rows they scroll past (z-index 1).
    for (const Heading& hd : headings) {
      float hy = std::max(hd.naturalY, viewTop);
      hy = std::min(hy, hd.sectionBottom - kHeadingH);
      hy = std::max(hy, hd.naturalY);
      // Sticky heading: only when it actually floats over rows does it need a
      // backing (near-opaque raised glass tint); at rest the card's glass shows.
      if (hy > hd.naturalY + 0.5f)
        cdl->AddRectFilled(ImVec2(left - 14.0f, hy), ImVec2(left + width + 14.0f, hy + kHeadingH), t.glassTintRaised);
      TextStyle hs = t.type.label;
      hs.color = hd.today ? t.accentText : t.textTertiary;
      hs.lineHeight = 1.5f;
      drawText(cdl, ImVec2(left, hy + 8.0f), hd.text, hs);
      cdl->AddLine(ImVec2(left, hy + kHeadingH - 0.5f), ImVec2(left + width, hy + kHeadingH - 0.5f), t.hairline);
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(fullW, y - origin.y));
  }
  ImGui::EndChild();
  ImGui::PopID();
}

}  // namespace shiba::ui::calendar
