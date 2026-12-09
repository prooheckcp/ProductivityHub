// pages/Home.tsx + Home.css and features/home/LiveClock.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../achievements/achievements_common.hpp"
#include "../stats/stats_data.hpp"
#include "../stats/stats_widgets.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::home {
namespace {

// ---- LiveClock ----------------------------------------------------------------------------
// toLocaleTimeString({hour, minute, second: '2-digit'}) and
// toLocaleDateString({weekday: 'long', month: 'long', day: 'numeric'}) in en-US.

std::string pad2(int v) { return (v < 10 ? "0" : "") + std::to_string(v); }

void liveClock() {
  const Tokens& t = tokens();
  const TimeMs now = core::nowMs();
  const core::LocalTime lt = core::toLocal(now);
  const int h12 = lt.hour % 12 == 0 ? 12 : lt.hour % 12;
  const std::string time = pad2(h12) + ":" + pad2(lt.minute) + ":" + pad2(lt.second) + (lt.hour < 12 ? " AM" : " PM");
  static const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char* kMonths[] = {"January", "February", "March",     "April",   "May",      "June",
                                  "July",    "August",   "September", "October", "November", "December"};
  const std::string date = std::string(kDays[lt.weekday]) + ", " + kMonths[lt.month] + " " + std::to_string(lt.day);
  // .live-clock: right-aligned, on the wallpaper (onBgText + its shadow). The time
  // is the page-title style with tabular digits so its width never changes
  // (no per-second relayout of the header); the date is secondary at 78%.
  // Both are drawn as single lines: wrapping at exactly the measured width
  // could break "10:42:07 AM" onto two lines.
  TextStyle ts = t.type.title;
  ts.color = t.onBgText;
  ts.shadow = true;
  ts.tabular = true;
  TextStyle ds = t.type.secondary;
  ds.color = t.onBgText;
  ds.shadow = true;
  ds.opacity = 0.78f;
  const float timeW = textSize(time, ts).x, dateW = textSize(date, ds).x;
  const float w = std::ceil(std::max(timeW, dateW));
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImVec2 p = window->DC.CursorPos;
  const float dateTop = p.y + lineBox(ts) + space::x0_5;
  drawText(window->DrawList, ImVec2(std::round(p.x + w - timeW), std::round(p.y)), time, ts);
  drawText(window->DrawList, ImVec2(std::round(p.x + w - dateW), std::round(dateTop)), date, ds);
  ImGui::Dummy(ImVec2(w, dateTop + lineBox(ds) - p.y));
  requestRedrawIn(static_cast<int>(1000 - now % 1000) + 5);
}

// ---- Timer cover images ---------------------------------------------------------------------

// Timer images are absolute paths into the identity's images folder. A path
// recorded under another <userData> (a copied data folder) is looked up under
// ours instead, so a scratch copy never reads the original folder.
std::shared_ptr<Texture> timerCover(const Opt<std::string>& imagePath) {
  static std::map<std::string, std::shared_ptr<Texture>> cache;
  if (!imagePath || imagePath->empty()) return image(ImageId::ShibaClock);
  auto it = cache.find(*imagePath);
  if (it != cache.end()) return it->second;
  std::string path = *imagePath;
  const std::string& root = app().userDataDir;
  if (!root.empty() && path.rfind(root, 0) != 0) {
    const std::string marker = "/productivityhub/";
    const auto at = path.find(marker);
    path = at != std::string::npos ? (std::filesystem::path(root) / path.substr(at + marker.size())).string() : std::string();
  }
  std::shared_ptr<Texture> tex;
  std::error_code ec;
  if (!path.empty() && std::filesystem::exists(path, ec)) tex = Texture::fromFile(path);
  if (!tex) tex = image(ImageId::ShibaClock);  // onError -> defaultCover
  cache[*imagePath] = tex;
  return tex;
}

// ---- Quick links ------------------------------------------------------------------------------

struct QuickLink {
  std::string title;
  std::string subtitle;
  std::function<void(ImDrawList*, ImRect)> thumb;
  std::function<void()> open;
};

// A quick link is a small glass tile (on the wallpaper, so not nested glass):
// padding 10px 14px around a 30px thumb and two lines (subheading + caption).
float quickLinkWidth(const QuickLink& q) {
  const Tokens& t = tokens();
  return std::ceil(14.0f + 30.0f + 10.0f + std::max(textSize(q.title, t.type.subheading).x, textSize(q.subtitle, t.type.caption).x) +
                   14.0f + 2.0f + 1.0f);
}

void quickLinks(const std::vector<QuickLink>& links) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  const TextStyle& titleStyle = t.type.subheading;
  const TextStyle& subStyle = t.type.caption;
  const float textH = lineBox(titleStyle) + 1.0f + lineBox(subStyle);
  const float h = std::round(std::max(30.0f, textH) + 20.0f + 2.0f);
  const float gapPx = space::x3;
  float x = start.x, y = start.y;
  ImGui::PushID("##quick-links");
  for (size_t i = 0; i < links.size(); ++i) {
    const QuickLink& q = links[i];
    const float w = std::min(quickLinkWidth(q), avail);
    if (x > start.x && x + w > start.x + avail) {
      x = start.x;
      y += h + gapPx;
    }
    const ImRect bb(ImVec2(x, y), ImVec2(x + w, y + h));
    ImGui::SetCursorScreenPos(bb.Min);
    ImGui::ItemSize(bb);
    const ImGuiID id = ImGui::GetID(static_cast<int>(i));
    ImGui::ItemAdd(bb, id);
    bool hovered = false, held = false;
    if (ImGui::ButtonBehavior(bb, id, &hovered, &held) && q.open) q.open();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    // Hover: lift 1px, deeper shadow and the neutral hover fill; press darkens.
    const float hoverT = tween(ImHashStr("hover", 0, id), hovered ? 1.0f : 0.0f, 140, Ease::Ease);
    const float pressT = tween(ImHashStr("press", 0, id), held ? 1.0f : 0.0f, 90, Ease::EaseOut);
    const float lift = std::round(-1.0f * hoverT * (1.0f - pressT));
    const ImVec2 mn(bb.Min.x, bb.Min.y + lift), mx(bb.Max.x, bb.Max.y + lift);
    GlassStyle gs;
    gs.rounding = t.radiusMd + space::x0_5;  // 12: a small glass tile
    gs.elevation = hoverT * 0.6f;
    glassPanel(dl, mn, mx, gs);
    if (hoverT > 0) dl->AddRectFilled(mn, mx, withAlpha(t.fillHover, hoverT), gs.rounding);
    if (pressT > 0) dl->AddRectFilled(mn, mx, withAlpha(t.fillPressed, pressT), gs.rounding);
    const ImRect thumb(ImVec2(mn.x + 15.0f, std::round(mn.y + (h - 30.0f) * 0.5f)),
                       ImVec2(mn.x + 45.0f, std::round(mn.y + (h - 30.0f) * 0.5f) + 30.0f));
    dl->AddRectFilled(thumb.Min, thumb.Max, t.fillSubtle, t.radiusSm);
    q.thumb(dl, thumb);
    dl->AddRect(thumb.Min, thumb.Max, t.hairline, t.radiusSm, 1.0f);
    const float tx = thumb.Max.x + 10.0f;
    const float tw = mx.x - 15.0f - tx;
    const float ty = std::round(mn.y + (h - textH) * 0.5f);
    drawText(dl, ImVec2(tx, ty), ellipsize(q.title, tw, titleStyle), titleStyle);
    drawText(dl, ImVec2(tx, ty + lineBox(titleStyle) + 1.0f), ellipsize(q.subtitle, tw, subStyle), subStyle);
    x += w + gapPx;
  }
  ImGui::PopID();
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, y + h - start.y));
}

// ---- Achievements cards -------------------------------------------------------------------------

void achievementIcon(ImDrawList* dl, ImVec2 p, AchievementCategory category, bool unlocked) {
  const Tokens& t = tokens();
  const ImVec2 mx(p.x + 28, p.y + 28);
  if (unlocked)
    fillAccentSheen(dl, p, mx, t.radiusSm);
  else
    dl->AddRectFilled(p, mx, t.fillSubtle, t.radiusSm);
  drawIcon(dl, achievements::categoryIcon(category), ImVec2(p.x + 6, p.y + 6), 16.0f,
           unlocked ? t.accentContrast : t.textTertiary);
  if (unlocked) achievements::drawCheckBadge(dl, ImVec2(p.x + 28 + 3 - 7, p.y + 28 + 3 - 7), 14.0f, 9.0f, 0.0f);
}

// Card title (type.heading) and 12px to the first row.
void cardTitle(const char* title) {
  text(title, tokens().type.heading);
  gap(space::x3);
}

void recentAchievements(const std::vector<AchievementSummary>& list) {
  const Tokens& t = tokens();
  cardTitle("Recently unlocked");
  const TextStyle& ts = t.type.subheading;
  const TextStyle& cs = t.type.caption;
  for (size_t i = 0; i < list.size(); ++i) {
    if (i) gap(space::x3);
    const AchievementSummary& a = list[i];
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImVec2 p = window->DC.CursorPos;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float textH = lineBox(ts) + lineBox(cs);
    const float rowH = std::max(28.0f, textH);
    achievementIcon(window->DrawList, ImVec2(p.x, std::round(p.y + (rowH - 28.0f) * 0.5f)), a.category, true);
    const float ty = std::round(p.y + (rowH - textH) * 0.5f);
    drawText(window->DrawList, ImVec2(p.x + 40.0f, ty), ellipsize(a.title, avail - 40.0f, ts), ts);
    drawText(window->DrawList, ImVec2(p.x + 40.0f, ty + lineBox(ts)), achievements::localeDate(a.unlockedAt.value_or(0)), cs);
    ImGui::Dummy(ImVec2(avail, rowH));
  }
}

void closeAchievements(const std::vector<AchievementSummary>& list) {
  const Tokens& t = tokens();
  cardTitle("Almost there");
  const TextStyle& ts = t.type.subheading;
  for (size_t i = 0; i < list.size(); ++i) {
    if (i) gap(space::x3);
    const AchievementSummary& a = list[i];
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImDrawList* dl = window->DrawList;
    const ImVec2 p = window->DC.CursorPos;
    const float avail = ImGui::GetContentRegionAvail().x;
    constexpr float kTrackH = 6.0f;
    const float textH = lineBox(ts) + space::x1_5 + kTrackH;
    const float rowH = std::max(28.0f, textH);
    achievementIcon(dl, ImVec2(p.x, std::round(p.y + (rowH - 28.0f) * 0.5f)), a.category, false);
    const float tx = p.x + 40.0f;
    const float ty = std::round(p.y + (rowH - textH) * 0.5f);
    const float pct = std::round(static_cast<float>(a.progress) * 100.0f) / 100.0f;
    drawText(dl, ImVec2(tx, ty), ellipsize(a.title, avail - 40.0f, ts), ts);
    const float trackY = ty + lineBox(ts) + space::x1_5;
    dl->AddRectFilled(ImVec2(tx, trackY), ImVec2(p.x + avail, trackY + kTrackH), t.fillSubtle, kTrackH * 0.5f);
    if (pct > 0)
      fillAccentSheen(dl, ImVec2(tx, trackY), ImVec2(std::max(tx + kTrackH, tx + (p.x + avail - tx) * pct), trackY + kTrackH), kTrackH * 0.5f);
    ImGui::Dummy(ImVec2(avail, rowH));
  }
}

// ---- Page ------------------------------------------------------------------------------------------

void drawHome(const Route&) {
  const Tokens& t = tokens();
  const HomeSummary* summary = stats::homeSummary();

  pageHeader("What are we doing today?", "", [] { liveClock(); });

  // .home__stats: three equal glass cards, gap 16, margin-bottom 24. Value in the
  // stat style (tabular), label secondary (the bare stat-tile recipe).
  auto statCard = [&](std::string value, std::string label) {
    return stats::GridCell{[value, label, &t] {
      text(value, t.type.stat);
      gap(space::x1);
      text(label, t.type.secondary);
    }};
  };
  stats::cardGrid("##home-stats", 3, space::x4,
                  {statCard(formatDuration(summary ? static_cast<double>(summary->timerMsToday) : 0), "Tracked on timers today"),
                   statCard(formatDuration(summary ? static_cast<double>(summary->appMsToday) : 0), "Spent in apps today"),
                   statCard(std::to_string(summary ? summary->tasksCompletedToday : 0), "Tasks completed today")});
  gap(space::x6);

  std::vector<QuickLink> links;
  if (summary) {
    for (const Timer& timer : summary->recentTimers) {
      const Opt<std::string> img = timer.imagePath;
      const std::string id = timer.id;
      links.push_back({timer.name, "Recent timer",
                       [img](ImDrawList* dl, ImRect r) {
                         if (auto tex = timerCover(img)) drawImage(dl, *tex, r.Min, r.Max, ImageFit::Cover, tokens().radiusSm);
                       },
                       [id] { navigate("/time-tracker", {{"openTimerId", id}}); }});
    }
    if (summary->recentProject) {
      const RecentProjectLink rp = *summary->recentProject;
      links.push_back({rp.projectName, "Completed \"" + rp.taskName + "\"",
                       [](ImDrawList* dl, ImRect r) {
                         drawIcon(dl, IconId::Check, ImVec2(r.Min.x + 7, r.Min.y + 7), 16.0f, tokens().success);
                       },
                       [id = rp.projectId] { navigate("/todo/" + id); }});
    }
    for (const RecentNoteLink& note : summary->recentNotes) {
      const std::string id = note.id;
      links.push_back({note.title.empty() ? "Untitled note" : note.title, "Recent note",
                       [](ImDrawList* dl, ImRect r) {
                         drawIcon(dl, IconId::Note, ImVec2(r.Min.x + 7, r.Min.y + 7), 16.0f, tokens().accentText);
                       },
                       [id] { navigate("/notes", {{"openNoteId", id}}); }});
    }
  }
  if (!links.empty()) {
    quickLinks(links);
  } else {
    emptyState("No recent activity yet", "Start a timer or complete a to-do to see quick links show up here.");
  }

  if (summary && (!summary->recentAchievements.empty() || !summary->closeAchievements.empty())) {
    gap(space::x5);
    std::vector<stats::GridCell> cells;
    if (!summary->recentAchievements.empty())
      cells.push_back({[summary] { recentAchievements(summary->recentAchievements); }});
    if (!summary->closeAchievements.empty()) cells.push_back({[summary] { closeAchievements(summary->closeAchievements); }});
    stats::cardGrid("##home-achievements", 2, space::x4, cells);
  }
}

SHIBA_SCREEN("home", drawHome);

}  // namespace
}  // namespace shiba::ui::home
