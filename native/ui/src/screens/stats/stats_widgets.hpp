// The building blocks of the Stats page and its detail modals: Stats.css's
// pill groups, lists and leaderboards, palette.ts, languageIcons.tsx,
// StatsChart.tsx / CodeLanguageChart.tsx (recharts, redrawn with ImDrawList)
// and DetailPanel.tsx.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::stats {

// palette.ts CHART_PALETTE.
ImU32 chartPalette(size_t index);

// getLanguageIcon(): the bundled PNG logo, else the coloured letter badge, else CodeIcon.
void drawLanguageIcon(ImDrawList* dl, ImVec2 pos, const std::string& language, float size);

// MEDALS[index] (🥇🥈🥉) drawn as a medal, centred in a box of `size`.
void drawMedal(ImDrawList* dl, ImVec2 center, int index, float size);

// .stats-section-title: 14.5px / 650, margin-bottom 14px.
void sectionTitle(const std::string& title);
// .stats-note: 13px secondary, line-height 1.6, wrapping.
void statsNote(const std::string& note);
// .todo-stats__big-number: 36px / 700.
void bigNumber(const std::string& value);

// A static panel for content inside glass (a modal or card): fillSubtle with a
// hairline outline, radius 10. Use instead of a nested card (no nested glass).
void beginInset(const char* id, ImVec2 padding = ImVec2(18.0f, 16.0f));
void endInset();

// .stats-range: a segmented strip of options (range / view toggles).
struct PillOption {
  std::string label;            // empty for an icon-only option
  std::optional<IconId> icon;   // .stats-range__option--icon
  bool active = false;
};
float pillGroupWidth(const std::vector<PillOption>& options);
// Returns the clicked option or -1. `rects` receives each option's box.
int pillGroup(const char* id, const std::vector<PillOption>& options, std::vector<ImRect>* rects = nullptr);

// .stats-columns: a two-column grid row (gap 16, margin-bottom 16) whose cards
// share the row height like CSS grid stretch. Each function draws one Card's
// content; `right` may be null (the left column then takes half the width).
void statsColumns(const char* id, const std::function<void()>& left, const std::function<void()>& right);

// A CSS grid of Cards: `columns` per row, `gap` between cells and rows, cards in
// one row stretched to the tallest. `alpha` fades a whole card (opacity). No
// margin after the last row.
struct GridCell {
  std::function<void()> draw;
  float alpha = 1.0f;
};
void cardGrid(const char* id, int columns, float gap, const std::vector<GridCell>& cells);

// .stats-list row: label (100px) | bar track (1fr) | value (64px), gap 10.
struct ListRowOptions {
  enum class Mode { Plain, LabelButton, RowButton } mode = Mode::Plain;
  std::function<void(ImDrawList*, ImVec2, float)> labelIcon;  // 16px icon before the label (gap 8)
  float iconSize = 16.0f;
};
// Returns true when the row (or its label button) was clicked.
bool statsListRow(const char* id, const std::string& label, float fraction, const std::string& value,
                  const ListRowOptions& options = {});
// Vertical gap between list rows (.stats-list gap: 10px).
inline constexpr float kStatsListGap = 10.0f;

// .leaderboard: a scroll box (max-height 360) of rows separated by 8px.
// `rowHeight` is the height of one row; `drawRow(i)` lays out row i.
void leaderboard(const char* id, int count, float rowHeight, const std::function<void(int)>& drawRow);
// One .leaderboard__row: rank or medal | icon + label (button) | value.
// `rowButton` makes the whole row the button (the language leaderboard).
bool leaderboardRow(const char* id, int index, const std::function<void(ImDrawList*, ImVec2)>& drawIcon,
                    float iconSize, const std::string& label, const std::string& value, bool rowButton);

// StatsChart / CodeLanguageChart.
enum class ChartView { Bar, Pie };
enum class ChartTicks { AppIcons, Plain, Language };
struct ChartEntry {
  std::string key;
  std::string label;
  int64_t ms = 0;
  Opt<std::string> appPath;
  Opt<std::string> category;
};
struct ChartOptions {
  ChartView view = ChartView::Bar;
  size_t limit = 8;
  ChartTicks ticks = ChartTicks::AppIcons;
  bool selectable = false;
};
// Returns the key of a clicked bar or slice, or nullopt.
std::optional<std::string> statsChart(const char* id, const std::vector<ChartEntry>& entries, const ChartOptions& options);
std::vector<ChartEntry> chartEntries(const std::vector<StatsEntry>& entries);
std::vector<ChartEntry> chartEntries(const std::vector<CodeStatsEntry>& entries);
std::vector<ChartEntry> chartEntries(const std::vector<AppDetailBucket>& entries);

// DetailPanel.tsx: range tabs, the three tiles, the breakdown chart, then `children`.
// `leading` draws the 32px icon/badge left of the range tabs.
void detailPanel(AppDetailRange* range, const TimeDetail* detail, const std::function<void(ImDrawList*, ImVec2)>& leading,
                 const std::function<void()>& children = nullptr);
// .detail-panel__badge: 32px sunken tile with a border, for timers and languages.
void drawDetailBadge(ImDrawList* dl, ImVec2 pos);
// .detail-panel__note: 11.5px tertiary, margin-top 8px.
void detailNote(const std::string& note);
// .detail-panel__section-title: 13px / 650, margin-bottom 10px.
void detailSectionTitle(const std::string& title);

}  // namespace shiba::ui::stats
