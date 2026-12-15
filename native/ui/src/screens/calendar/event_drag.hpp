// Port of features/calendar/useEventDrag.ts: drag-to-reschedule, shared by the
// month grid and the day/week time grid.
//
// The views register their drop zones (the TS `data-day-start` elements) while
// they draw; the drag resolves the target by hit-testing the pointer against
// them, so no view needs drag-aware code beyond calling onPointerDown.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/logic/calendar_grid.hpp"

namespace shiba::ui::calendar {

using shiba::TimeMs;
using core::calgrid::CalendarItem;

enum class DragMode { Day, Time };

struct DragPreview {
  std::string key;
  TimeMs startMs = 0;
  TimeMs endMs = 0;
};

class EventDrag {
 public:
  // Clears last frame's drop zones. Call before the views draw.
  void beginFrame(DragMode mode);
  // A drop zone: `rect` is the element's full box (for the time ratio),
  // `visible` the part actually on screen (for the hit test).
  void addZone(const ImRect& rect, const ImRect& visible, TimeMs dayStartMs);
  // A press on an item (left button). Ignored for read-only items.
  void onPointerDown(const CalendarItem& item);

  struct Commit {
    CalendarItem item;
    TimeMs startMs = 0;
    TimeMs endMs = 0;
  };
  // After the views drew: follows the pointer, ends the drag on release or
  // Escape. Returns the move to commit when a real move was dropped.
  std::optional<Commit> endFrame();

  const std::optional<DragPreview>& preview() const { return preview_; }
  // Bumps whenever the preview changes, for cache keys.
  uint64_t previewVersion() const { return previewVersion_; }
  bool dragging() const { return active_; }
  // True while a click should be ignored because it's the tail of a drag.
  bool shouldSuppressClick() const;

 private:
  struct Zone {
    ImRect rect;
    ImRect visible;
    TimeMs dayStartMs;
  };
  struct Origin {
    CalendarItem item;
    ImVec2 pointer;
    // Offset between the pointer and the item's start, so the block keeps its
    // grab point instead of snapping its top edge to the cursor.
    TimeMs grabOffsetMs = 0;
    TimeMs durationMs = 0;
  };
  const Zone* zoneAt(ImVec2 p) const;
  void setPreview(std::optional<DragPreview> p);
  void finish();

  DragMode mode_ = DragMode::Day;
  std::vector<Zone> zones_;
  std::optional<Origin> origin_;
  bool active_ = false;
  std::optional<DragPreview> preview_;
  uint64_t previewVersion_ = 0;
  double suppressClicksUntil_ = 0;
};

// Swap the dragged item's times for its live preview, so every view reflows
// through its normal layout path instead of needing drag-aware rendering.
std::vector<CalendarItem> applyDragPreview(const std::vector<CalendarItem>& items,
                                           const std::optional<DragPreview>& preview);

}  // namespace shiba::ui::calendar
