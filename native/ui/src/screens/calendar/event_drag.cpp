#include "event_drag.hpp"

#include <algorithm>
#include <cmath>

#include "shiba/core/time_util.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui::calendar {
namespace {

namespace cg = core::calgrid;

// Pixels the pointer must travel before a press becomes a drag. Without this,
// the tiny movement in an ordinary click would reschedule the event instead of
// opening it.
constexpr float kDragThresholdPx = 4.0f;

// How long clicks are swallowed after a drag ends, so the release doesn't open
// the edit dialog for the event just dropped, or create one on the cell under it.
constexpr double kClickSuppressionS = 0.3;

constexpr int64_t kSnapMinutes = 15;

TimeMs snap(double ms) {
  const double step = static_cast<double>(kSnapMinutes * 60000);
  return static_cast<TimeMs>(std::floor(ms / step + 0.5) * step);  // Math.round
}

double ratioIn(const ImRect& r, float y) {
  return std::clamp(static_cast<double>((y - r.Min.y) / std::max(1.0f, r.GetHeight())), 0.0, 1.0);
}

}  // namespace

void EventDrag::beginFrame(DragMode mode) {
  mode_ = mode;
  zones_.clear();
}

void EventDrag::addZone(const ImRect& rect, const ImRect& visible, TimeMs dayStartMs) {
  zones_.push_back(Zone{rect, visible, dayStartMs});
}

const EventDrag::Zone* EventDrag::zoneAt(ImVec2 p) const {
  for (auto it = zones_.rbegin(); it != zones_.rend(); ++it)
    if (it->visible.Contains(p)) return &*it;
  // Just above or below a column (the pointer overshot the scroll area while
  // dragging): still that column, so the drop isn't silently lost.
  constexpr float kOvershootPx = 80.0f;
  for (auto it = zones_.rbegin(); it != zones_.rend(); ++it)
    if (p.x >= it->visible.Min.x && p.x < it->visible.Max.x && p.y >= it->visible.Min.y - kOvershootPx &&
        p.y < it->visible.Max.y + kOvershootPx)
      return &*it;
  return nullptr;
}

void EventDrag::onPointerDown(const CalendarItem& item) {
  // Never for things this page doesn't own: alarms, task deadlines, and events
  // on read-only Google calendars.
  if (item.readOnly || !item.eventId) return;
  const ImVec2 p = ImGui::GetIO().MousePos;
  Origin o{item, p, 0, std::max<TimeMs>(0, item.endMs - item.startMs)};
  if (mode_ == DragMode::Time) {
    if (const Zone* z = zoneAt(p)) {
      const double at = static_cast<double>(z->dayStartMs) + ratioIn(z->rect, p.y) * static_cast<double>(cg::kDayMs);
      o.grabOffsetMs = static_cast<TimeMs>(static_cast<double>(item.startMs) - at);
    }
  }
  origin_ = o;
  active_ = false;
}

void EventDrag::setPreview(std::optional<DragPreview> p) {
  const bool same = (!p && !preview_) || (p && preview_ && p->key == preview_->key && p->startMs == preview_->startMs &&
                                          p->endMs == preview_->endMs);
  if (same) return;
  preview_ = std::move(p);
  ++previewVersion_;
  requestRedraw();
}

void EventDrag::finish() {
  origin_.reset();
  active_ = false;
  setPreview(std::nullopt);
}

std::optional<EventDrag::Commit> EventDrag::endFrame() {
  if (!origin_) return std::nullopt;
  const ImGuiIO& io = ImGui::GetIO();

  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    finish();
    return std::nullopt;
  }

  if (!io.MouseDown[0]) {
    std::optional<Commit> commit;
    if (active_) {
      suppressClicksUntil_ = ImGui::GetTime() + kClickSuppressionS;
      // Only commit a real move; dropping an event back where it started
      // shouldn't mark it dirty or (for Google events) trigger a push.
      if (preview_ && preview_->startMs != origin_->item.startMs)
        commit = Commit{origin_->item, preview_->startMs, preview_->endMs};
    }
    finish();
    return commit;
  }

  const ImVec2 p = io.MousePos;
  if (!active_) {
    const float travelled = std::hypot(p.x - origin_->pointer.x, p.y - origin_->pointer.y);
    if (travelled < kDragThresholdPx) return std::nullopt;
    active_ = true;
  }
  ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);  // cursor: grabbing

  const Zone* target = zoneAt(p);
  if (!target) return std::nullopt;
  TimeMs startMs;
  if (mode_ == DragMode::Time) {
    startMs = snap(static_cast<double>(target->dayStartMs) + ratioIn(target->rect, p.y) * static_cast<double>(cg::kDayMs) +
                   static_cast<double>(origin_->grabOffsetMs));
  } else {
    // Month cells carry no time, so only the date changes — the event keeps
    // the time of day it already had.
    const double shift = static_cast<double>(target->dayStartMs - cg::startOfDay(origin_->item.startMs)) /
                         static_cast<double>(cg::kDayMs);
    startMs = cg::addDays(origin_->item.startMs, static_cast<int>(std::floor(shift + 0.5)));
  }
  setPreview(DragPreview{origin_->item.key, startMs, startMs + origin_->durationMs});
  return std::nullopt;
}

bool EventDrag::shouldSuppressClick() const {
  // While the drag is live this frame (its release is processed after the views
  // drew) the release click belongs to the drag too.
  return active_ || ImGui::GetTime() < suppressClicksUntil_;
}

std::vector<CalendarItem> applyDragPreview(const std::vector<CalendarItem>& items,
                                           const std::optional<DragPreview>& preview) {
  if (!preview) return items;
  std::vector<CalendarItem> out = items;
  for (CalendarItem& item : out) {
    if (item.key == preview->key) {
      item.startMs = preview->startMs;
      item.endMs = preview->endMs;
      item.dragging = true;
    }
  }
  return out;
}

}  // namespace shiba::ui::calendar
