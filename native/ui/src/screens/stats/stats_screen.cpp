// pages/Stats.tsx + Stats.css, with features/stats/TodoStatsPanel,
// CodeStatsPanel, InstallExtensionCard and the four detail modals.
//
// SHIBA_DEBUG_STATE (comma separated) opens a state for screenshots:
//   pie, range=1d|7d|30d|all, calendar, app=first|<name>, timer=first|<id>,
//   language=first|<name>, project=first|<key>, category=<name>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "app_icons.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"
#include "stats_data.hpp"
#include "stats_widgets.hpp"

namespace shiba::ui::stats {
namespace {

constexpr const char* kMarketplaceUrl =
    "https://marketplace.visualstudio.com/items?itemName=VascoSoares.shiba-track-coding-tracker";
constexpr TimeMs kConnectedWindowMs = 5 * 60 * 1000;  // CODE_TRACKER_CONNECTED_WINDOW_MS
constexpr TimeMs kDayMs = 24LL * 60 * 60 * 1000;

// ---- Date inputs (toDateInputValue / new Date('YYYY-MM-DD')): both UTC. -------------

int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

std::optional<TimeMs> parseDateInput(const std::string& s) {
  int y = 0, m = 0, d = 0;
  char extra = 0;
  if (std::sscanf(s.c_str(), "%d-%d-%d%c", &y, &m, &d, &extra) != 3) return std::nullopt;
  if (m < 1 || m > 12 || d < 1 || d > 31) return std::nullopt;
  return daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d)) * kDayMs;
}

// ---- Page state ----------------------------------------------------------------------------

struct StatsState {
  StatsRangeKey range = StatsRangeKey::Day7;
  ChartView view = ChartView::Bar;
  std::optional<std::string> category;
  bool showCalendar = false;
  std::string customStart = core::utcDateKey(core::nowMs() - 7 * kDayMs);
  std::string customEnd = core::utcDateKey(core::nowMs());
  std::optional<TimeMs> appliedStart, appliedEnd;
  // Modals
  bool appOpen = false, timerOpen = false, languageOpen = false, projectOpen = false;
  std::string selectedApp, selectedTimer, selectedLanguage, selectedProject;
  AppDetailRange appRange = AppDetailRange::Week, timerRange = AppDetailRange::Week,
                 languageRange = AppDetailRange::Week;
  // SHIBA_DEBUG_STATE picks that need data first.
  std::string pendingApp, pendingTimer, pendingLanguage, pendingProject;
};

StatsState& state() {
  static StatsState s = [] {
    StatsState st;
    const char* env = std::getenv("SHIBA_DEBUG_STATE");
    if (!env) return st;
    std::stringstream ss(env);
    std::string item;
    while (std::getline(ss, item, ',')) {
      const auto eq = item.find('=');
      const std::string k = item.substr(0, eq);
      const std::string v = eq == std::string::npos ? "" : item.substr(eq + 1);
      if (k == "pie") st.view = ChartView::Pie;
      if (k == "calendar") st.showCalendar = true;
      if (k == "range") {
        if (v == "1d") st.range = StatsRangeKey::Day1;
        if (v == "30d") st.range = StatsRangeKey::Day30;
        if (v == "all") st.range = StatsRangeKey::All;
      }
      if (k == "category") st.category = v;
      if (k == "app") st.pendingApp = v;
      if (k == "timer") st.pendingTimer = v;
      if (k == "language") st.pendingLanguage = v;
      if (k == "project") st.pendingProject = v;
    }
    return st;
  }();
  return s;
}

void applyDebugPicks(StatsState& st, const StatsBundle& b) {
  auto pick = [](std::string& pending, std::string& selected, bool& open, const auto& list) {
    if (pending.empty()) return;
    if (pending != "first") {
      selected = pending;
      open = true;
    } else if (!list.empty()) {
      selected = list.front().key;
      open = true;
    }
    pending.clear();
  };
  pick(st.pendingApp, st.selectedApp, st.appOpen, b.stats.apps);
  pick(st.pendingTimer, st.selectedTimer, st.timerOpen, b.stats.timers);
  pick(st.pendingLanguage, st.selectedLanguage, st.languageOpen, b.code.byLanguage);
  pick(st.pendingProject, st.selectedProject, st.projectOpen, b.code.byProject);
}

std::string rangeLabelFull(StatsRangeKey r) {
  switch (r) {
    case StatsRangeKey::Day1: return "last 24 hours";
    case StatsRangeKey::Day7: return "last 7 days";
    case StatsRangeKey::Day30: return "last 30 days";
    case StatsRangeKey::All: return "all time";
    case StatsRangeKey::Custom: return "custom range";
  }
  return "";
}

// ---- Toolbar (PageHeader actions) -----------------------------------------------------------

ImRect g_calendarButton;

std::vector<PillOption> rangeOptions(const StatsState& st) {
  return {{"24h", std::nullopt, st.range == StatsRangeKey::Day1},
          {"7d", std::nullopt, st.range == StatsRangeKey::Day7},
          {"30d", std::nullopt, st.range == StatsRangeKey::Day30},
          {"All time", std::nullopt, st.range == StatsRangeKey::All},
          {"", IconId::Calendar, st.range == StatsRangeKey::Custom}};
}

std::vector<PillOption> viewOptions(const StatsState& st) {
  return {{"Bar", std::nullopt, st.view == ChartView::Bar}, {"Pie", std::nullopt, st.view == ChartView::Pie}};
}

void toolbar(StatsState& st, bool showViews) {
  // .stats-toolbar: column, align-items flex-end, gap 8.
  const auto ranges = rangeOptions(st);
  const auto views = viewOptions(st);
  const float rw = pillGroupWidth(ranges);
  const float vw = showViews ? pillGroupWidth(views) : 0.0f;
  const float w = std::max(rw, vw);
  const ImVec2 start = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(ImVec2(start.x + w - rw, start.y));
  std::vector<ImRect> rects;
  const int r = pillGroup("##ranges", ranges, &rects);
  g_calendarButton = rects.back();
  static const StatsRangeKey kKeys[] = {StatsRangeKey::Day1, StatsRangeKey::Day7, StatsRangeKey::Day30, StatsRangeKey::All};
  if (r >= 0 && r < 4) st.range = kKeys[r];
  if (r == 4) st.showCalendar = !st.showCalendar;
  if (showViews) {
    gap(space::x2);
    ImGui::SetCursorScreenPos(ImVec2(start.x + w - vw, ImGui::GetCursorScreenPos().y));
    const int v = pillGroup("##views", views);
    if (v >= 0) st.view = v == 0 ? ChartView::Bar : ChartView::Pie;
  }
}

// .stats-popover under the calendar button (right-aligned to it, 8px below): a
// raised-glass popover with the two date fields and the Apply button.
void calendarPopover(StatsState& st) {
  if (!st.showCalendar) return;
  constexpr float kW = 220.0f, kPad = 14.0f, kMargin = 24.0f;
  ImGui::SetNextWindowPos(ImVec2(std::round(g_calendarButton.Max.x + 3.0f - kW - kMargin),
                                 std::round(g_calendarButton.Max.y + 3.0f + space::x2 - kMargin)));
  ImGui::SetNextWindowSize(ImVec2(kW + 2 * kMargin, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kMargin + kPad, kMargin + kPad));
  ImGui::Begin("##stats-popover", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  // The transparent shadow margin above the panel overlaps the calendar pill;
  // punch it out of hit-testing so a second click on the pill still closes it.
  ImGui::SetWindowHitTestHole(window, window->Pos, ImVec2(window->Size.x, kMargin));
  ImDrawList* dl = window->DrawList;
  ImDrawListSplitter split;
  split.Split(dl, 2);
  split.SetCurrentChannel(dl, 1);
  ImGui::BeginGroup();
  sectionLabel("Custom range");
  auto field = [&](const char* label, const char* id, std::string* value) {
    formLabel(label);
    TextInputOptions o;
    o.placeholder = "YYYY-MM-DD";
    o.width = kW - 2 * kPad;
    textInput(id, value, o);
    gap(10);
  };
  field("Start", "##start", &st.customStart);
  field("End", "##end", &st.customEnd);
  gap(space::x0_5);
  ButtonOptions bo{ButtonVariant::Primary};
  bo.width = kW - 2 * kPad;
  if (button("Apply##apply", bo)) {
    const auto s = parseDateInput(st.customStart), e = parseDateInput(st.customEnd);
    if (s && e) {
      st.appliedStart = *s;
      st.appliedEnd = *e + kDayMs - 1;
      st.range = StatsRangeKey::Custom;
    }
    st.showCalendar = false;
  }
  ImGui::EndGroup();
  const ImRect panel(ImVec2(window->Pos.x + kMargin, window->Pos.y + kMargin),
                     ImVec2(window->Pos.x + kMargin + kW, ImGui::GetItemRectMax().y + kPad));
  split.SetCurrentChannel(dl, 0);
  GlassStyle gs;
  gs.level = GlassLevel::Raised;
  gs.rounding = 12.0f;
  gs.elevation = 0.6f;
  glassPanel(dl, panel.Min, panel.Max, gs);
  split.Merge(dl);
  ImGui::End();
}

// ---- Category filter pills (.stats-category-row) ------------------------------------------------

void categoryRow(StatsState& st, const StatsBundle* b) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const float avail = ImGui::GetContentRegionAvail().x;
  const ImVec2 start(std::round(window->DC.CursorPos.x), std::round(window->DC.CursorPos.y));
  struct Pill {
    std::string label;
    IconId icon;
    bool active;
    std::optional<std::string> value;
  };
  std::vector<Pill> pills{{"All apps", IconId::Filter, !st.category.has_value(), std::nullopt}};
  if (b)
    for (const std::string& c : b->stats.availableCategories) pills.push_back({c, categoryIcon(c), st.category == c, c});
  // The chip recipe; these sit on the wallpaper, so each one stands on a
  // chrome-glass pill (the chip's own fills are translucent).
  const Tokens& t = tokens();
  const float h = t.controlHSm;
  const float chipGap = space::x1_5;
  float x = start.x, y = start.y;
  ImDrawList* dl = window->DrawList;
  ImGui::PushID("##category-row");
  for (size_t i = 0; i < pills.size(); ++i) {
    const Pill& p = pills[i];
    // chip(): 11px padding, 13px icon + 5px gap, 12.5/500 (600 selected) label.
    const float w = std::ceil(11.0f * 2 + 13.0f + 5.0f + textSize(p.label, 12.5f, p.active ? 600 : 500).x);
    if (x > start.x && x + w > start.x + avail) {
      x = start.x;
      y += h + space::x2;
    }
    GlassStyle gs;
    gs.level = GlassLevel::Chrome;
    gs.rounding = h * 0.5f;
    gs.shadow = true;
    glassPanel(dl, ImVec2(x, y), ImVec2(x + w, y + h), gs);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::PushID(static_cast<int>(i));
    if (chip("##cat", p.label, p.active, p.icon)) {
      if (!p.value)
        st.category.reset();
      else
        st.category = (st.category == p.value) ? std::nullopt : p.value;
    }
    ImGui::PopID();
    x += w + chipGap;
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, y + h - start.y));
  gap(18);
}

// ---- Panels ------------------------------------------------------------------------------------

void timersPanel(StatsState& st, const StatsBundle& b) {
  statsColumns("##timers", [&] {
    sectionTitle("Timers");
    ChartOptions o;
    o.view = st.view;
    o.limit = 15;
    o.selectable = true;
    if (auto key = statsChart("##timers-chart", chartEntries(b.stats.timers), o)) {
      st.selectedTimer = *key;
      st.timerOpen = true;
      st.timerRange = AppDetailRange::Week;
    }
    statsNote("Click a timer to see how its time is spread out.");
  }, nullptr);
}

void appsPanel(StatsState& st, const StatsBundle& b) {
  const StatsResult& s = b.stats;
  auto openApp = [&](const std::string& key) {
    st.selectedApp = key;
    st.appOpen = true;
    st.appRange = AppDetailRange::Week;
  };
  statsColumns(
      "##apps",
      [&] {
        sectionTitle("Apps");
        ChartOptions o;
        o.view = st.view;
        o.limit = 15;
        o.selectable = true;
        if (auto key = statsChart("##apps-chart", chartEntries(s.apps), o)) openApp(*key);
      },
      [&] {
        sectionTitle(st.range == StatsRangeKey::All ? "All-time app leaderboard"
                                                    : "App leaderboard · " + rangeLabelFull(st.range));
        if (s.apps.empty()) {
          emptyState("No app activity tracked in this range");
          return;
        }
        leaderboard("##app-leaderboard", static_cast<int>(s.apps.size()), 19.5f, [&](int i) {
          const StatsEntry& e = s.apps[static_cast<size_t>(i)];
          if (leaderboardRow("##row", i, [&](ImDrawList* dl, ImVec2 p) { drawAppIcon(dl, p, e.appPath, e.category, 18.0f); },
                             18.0f, e.label, formatDuration(static_cast<double>(e.ms)), false))
            openApp(e.key);
        });
      });
  statsColumns("##by-category", [&] {
    sectionTitle("By category");
    if (!s.categorySupport) {
      statsNote(
          "Automatic category detection is macOS-only — categories shown here (and on Windows) come from a "
          "locally-known list of common apps, so less common apps may show as Uncategorized.");
    }
    if (s.categories.empty()) {
      emptyState("No categorized app activity in this range");
      return;
    }
    const double top = static_cast<double>(s.categories.front().ms);
    for (size_t i = 0; i < s.categories.size(); ++i) {
      const StatsEntry& e = s.categories[i];
      if (i) gap(kStatsListGap);
      ImGui::PushID(static_cast<int>(i));
      ListRowOptions o;
      o.mode = ListRowOptions::Mode::LabelButton;
      if (statsListRow("##cat", e.label, top > 0 ? static_cast<float>(e.ms / top) : 0.0f,
                       formatDuration(static_cast<double>(e.ms)), o))
        st.category = st.category == e.key ? std::nullopt : std::optional<std::string>(e.key);
      ImGui::PopID();
    }
  }, nullptr);
}

void todoPanel(const TodoStatsResult& s) {
  statsColumns(
      "##todo",
      [&] {
        sectionTitle("Tasks completed");
        bigNumber(std::to_string(s.totalCompleted));
        statsNote("in this range");
      },
      [&] {
        sectionTitle("By project");
        if (s.byProject.empty()) {
          emptyState("No completed tasks in this range");
          return;
        }
        const float top = static_cast<float>(s.byProject.front().count);
        for (size_t i = 0; i < s.byProject.size(); ++i) {
          if (i) gap(kStatsListGap);
          ImGui::PushID(static_cast<int>(i));
          const TodoStatsEntry& e = s.byProject[i];
          statsListRow("##p", e.label, top > 0 ? e.count / top : 0.0f, std::to_string(e.count));
          ImGui::PopID();
        }
      });
}

// InstallExtensionCard.tsx
void installExtensionCard() {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  beginCard("##install-extension");
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  const ImGuiID hKey = ImGui::GetID("text-h");
  const float textH = window->StateStorage.GetFloat(hKey, 56.0f);
  const float rowH = std::max(56.0f, textH);
  if (auto img = image(ImageId::VscodeExtensionIcon)) {
    const ImVec2 ip(start.x, start.y + (rowH - 56.0f) * 0.5f);
    drawImage(window->DrawList, *img, ip, ImVec2(ip.x + 56, ip.y + 56), ImageFit::Cover, t.radiusMd);
  }
  const float tx = start.x + 56.0f + 20.0f;
  ImGui::SetCursorScreenPos(ImVec2(tx, std::round(start.y + (rowH - textH) * 0.5f)));
  const float savedMax = window->ContentRegionRect.Max.x;
  ImGui::BeginGroup();
  sectionTitle("Connect your editor to track coding time");
  statsNote(
      "Install the Shiba Track VS Code extension to start tracking how long you spend coding, per project, file, and "
      "language.");
  gap(space::x3);
  // .install-extension__button: the primary button (opens the marketplace).
  if (button("Get the extension##get-extension", ButtonOptions{ButtonVariant::Primary})) SDL_OpenURL(kMarketplaceUrl);
  ImGui::EndGroup();
  window->ContentRegionRect.Max.x = savedMax;
  const float h = ImGui::GetItemRectSize().y;
  if (std::fabs(h - textH) > 0.5f) {
    window->StateStorage.SetFloat(hKey, h);
    requestRedraw();
  }
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, rowH));
  endCard();
  gap(space::x4);
}

void codePanel(StatsState& st, const CodeStatsResult& s) {
  const Opt<TimeMs> last = codeLastHeartbeatAt();
  const bool recentlyConnected = last && core::nowMs() - *last < kConnectedWindowMs;
  if (!recentlyConnected) installExtensionCard();

  auto openLanguage = [&](const std::string& key) {
    st.selectedLanguage = key;
    st.languageOpen = true;
    st.languageRange = AppDetailRange::Week;
  };
  statsColumns(
      "##code-top",
      [&] {
        sectionTitle("Total coding time");
        bigNumber(formatDuration(static_cast<double>(s.totalMs)));
        statsNote(s.importedMs > 0 ? "in this range — includes " + formatDuration(static_cast<double>(s.importedMs)) +
                                         " imported from WakaTime"
                                   : "in this range, tracked from your editor");
      },
      [&] {
        sectionTitle("By language");
        if (s.byLanguage.empty()) {
          emptyState("No coding activity tracked in this range");
          return;
        }
        leaderboard("##language-leaderboard", static_cast<int>(s.byLanguage.size()), 22.0f, [&](int i) {
          const CodeStatsEntry& e = s.byLanguage[static_cast<size_t>(i)];
          if (leaderboardRow("##row", i, [&](ImDrawList* dl, ImVec2 p) { drawLanguageIcon(dl, p, e.key, 22.0f); }, 22.0f,
                             e.label, formatDuration(static_cast<double>(e.ms)), true))
            openLanguage(e.key);
          if (ImGui::IsItemHovered()) tooltip(("See how your " + e.label + " time is spread out").c_str());
        });
      });
  statsColumns(
      "##code-bottom",
      [&] {
        sectionTitle("By language (chart)");
        ChartOptions o;
        o.view = st.view;
        o.limit = 8;
        o.ticks = ChartTicks::Language;
        o.selectable = true;
        if (auto key = statsChart("##language-chart", chartEntries(s.byLanguage), o)) openLanguage(*key);
      },
      [&] {
        sectionTitle("By project");
        if (s.byProject.empty()) {
          emptyState("No coding activity tracked in this range");
          return;
        }
        const double top = static_cast<double>(s.byProject.front().ms);
        for (size_t i = 0; i < s.byProject.size(); ++i) {
          if (i) gap(kStatsListGap);
          ImGui::PushID(static_cast<int>(i));
          const CodeStatsEntry& e = s.byProject[i];
          ListRowOptions o;
          o.mode = ListRowOptions::Mode::RowButton;
          if (statsListRow("##proj", e.label, top > 0 ? static_cast<float>(e.ms / top) : 0.0f,
                           formatDuration(static_cast<double>(e.ms)), o)) {
            st.selectedProject = e.key;
            st.projectOpen = true;
          }
          ImGui::PopID();
        }
      });
}

// ---- Modals -----------------------------------------------------------------------------------

void appDetailModal(StatsState& st) {
  ModalOptions mo;
  mo.width = 680;
  mo.id = "stats-app-detail";
  if (!beginModal(st.selectedApp, &st.appOpen, mo)) return;
  const AppDetailResult* d = appDetail(st.selectedApp, st.appRange);
  const Opt<std::string> path = d ? d->appPath : std::nullopt;
  detailPanel(&st.appRange, d, [&](ImDrawList* dl, ImVec2 p) { drawAppIcon(dl, p, path, std::nullopt, 32.0f); });
  endModal();
}

void timerDetailModal(StatsState& st, const StatsBundle* b) {
  const TimerDetailResult* d = st.timerOpen ? timerDetail(st.selectedTimer, st.timerRange) : nullptr;
  std::string title = "Timer";
  if (d && d->timerId == st.selectedTimer) {
    title = d->name;
  } else if (b) {
    for (const StatsEntry& e : b->stats.timers)
      if (e.key == st.selectedTimer) title = e.label;
  }
  ModalOptions mo;
  mo.width = 680;
  mo.id = "stats-timer-detail";
  if (!beginModal(title, &st.timerOpen, mo)) return;
  detailPanel(&st.timerRange, d,
              [](ImDrawList* dl, ImVec2 p) {
                drawDetailBadge(dl, p);
                drawIcon(dl, IconId::Timer, ImVec2(p.x + 6, p.y + 6), 20.0f, tokens().accentText);
              },
              [&] {
                if (d && d->deleted)
                  detailNote("This timer has been deleted — you’re looking at the sessions it left behind.");
              });
  endModal();
}

void languageDetailModal(StatsState& st) {
  ModalOptions mo;
  mo.width = 680;
  mo.id = "stats-language-detail";
  if (!beginModal(st.selectedLanguage, &st.languageOpen, mo)) return;
  const LanguageDetailResult* d = languageDetail(st.selectedLanguage, st.languageRange);
  const std::string lang = st.selectedLanguage;
  detailPanel(&st.languageRange, d,
              [&](ImDrawList* dl, ImVec2 p) {
                drawDetailBadge(dl, p);
                drawLanguageIcon(dl, ImVec2(p.x + 5, p.y + 5), lang, 22.0f);
              },
              [&] {
                detailSectionTitle("Projects using " + lang);
                beginInset("##projects");
                const std::vector<CodeStatsEntry> empty;
                const auto& byProject = d ? d->byProject : empty;
                if (byProject.empty()) {
                  emptyState("No " + lang + " tracked in this range");
                } else {
                  // topProjectMs is the first entry's total, so the leader always
                  // fills the track and the rest read as a share of it.
                  const double top = static_cast<double>(byProject.front().ms);
                  for (size_t i = 0; i < byProject.size(); ++i) {
                    if (i) gap(kStatsListGap);
                    ImGui::PushID(static_cast<int>(i));
                    statsListRow("##p", byProject[i].label, top > 0 ? static_cast<float>(byProject[i].ms / top) : 0.0f,
                                 formatDuration(static_cast<double>(byProject[i].ms)));
                    ImGui::PopID();
                  }
                }
                endInset();
                if (d && d->importedMs > 0)
                  detailNote("Includes " + formatDuration(static_cast<double>(d->importedMs)) +
                             " imported from WakaTime, which carries no project attribution — it all lands in a single "
                             "bucket.");
              });
  endModal();
}

void projectFilesModal(StatsState& st, const StatsBundle* b) {
  const CodeStatsEntry* project = nullptr;
  if (b)
    for (const CodeStatsEntry& e : b->code.byProject)
      if (e.key == st.selectedProject) project = &e;
  if (!project) st.projectOpen = false;
  ModalOptions mo;
  mo.width = 560;
  mo.id = "stats-project-files";
  if (!beginModal(project ? project->label : "", &st.projectOpen, mo)) return;
  const auto it = b->code.byProjectFile.find(project->key);
  const std::vector<CodeStatsEntry> none;
  const auto& files = it != b->code.byProjectFile.end() ? it->second : none;
  if (files.empty()) {
    emptyState("No coding activity tracked in this range");
  } else {
    const double top = static_cast<double>(files.front().ms);
    for (size_t i = 0; i < files.size(); ++i) {
      if (i) gap(kStatsListGap);
      ImGui::PushID(static_cast<int>(i));
      const CodeStatsEntry& f = files[i];
      ListRowOptions o;
      const std::string lang = f.language ? *f.language : "Other";
      o.labelIcon = [lang](ImDrawList* dl, ImVec2 p, float size) { drawLanguageIcon(dl, p, lang, size); };
      statsListRow("##f", f.label, top > 0 ? static_cast<float>(f.ms / top) : 0.0f, formatDuration(static_cast<double>(f.ms)),
                   o);
      if (ImGui::IsItemHovered()) tooltip(f.key.c_str());
      ImGui::PopID();
    }
  }
  endModal();
}

// ---- Page ----------------------------------------------------------------------------------------

void drawStats(const Route& route) {
  StatsState& st = state();
  const auto it = route.params.find("category");
  std::string active = it != route.params.end() ? it->second : "timers";
  if (active != "timers" && active != "apps" && active != "todo" && active != "code") active = "timers";

  StatsQuery query;
  query.range = st.range;
  if (st.range == StatsRangeKey::Custom) {
    query.startMs = st.appliedStart;
    query.endMs = st.appliedEnd;
  }
  query.category = st.category;
  const StatsBundle* b = statsFor(query);
  if (b) applyDebugPicks(st, *b);

  pageHeader("Stats", "See where your time actually goes.", [&] { toolbar(st, active != "todo"); });

  if (active == "apps") categoryRow(st, b);
  if (b) {
    if (active == "timers") timersPanel(st, *b);
    if (active == "apps") appsPanel(st, *b);
    if (active == "todo") todoPanel(b->todo);
    if (active == "code") codePanel(st, b->code);
  }

  appDetailModal(st);
  timerDetailModal(st, b);
  languageDetailModal(st);
  projectFilesModal(st, b);
  calendarPopover(st);
}

SHIBA_SCREEN("stats", drawStats);

}  // namespace
}  // namespace shiba::ui::stats
