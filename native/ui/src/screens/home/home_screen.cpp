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
  // .live-clock: right-aligned; time 28px / 700, date 12.5px at 75%, both on-bg with the text shadow.
  const float w = std::max(textSize(time, 28.0f, 700).x, textSize(date, 12.5f).x);
  ImGui::BeginGroup();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(w, 0));
  ImGui::SetCursorScreenPos(p);
  TextStyle ts{28.0f, 700, t.onBgText, 1.5f};
  ts.shadow = true;
  ts.align = 1.0f;
  ts.wrapWidth = w;
  ts.wrap = true;
  text(time, ts);
  gap(2);
  TextStyle ds{12.5f, 400, t.onBgText, 1.5f};
  ds.shadow = true;
  ds.opacity = 0.75f;
  ds.align = 1.0f;
  ds.wrap = true;
  ds.wrapWidth = w;
  text(date, ds);
  ImGui::EndGroup();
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

float quickLinkWidth(const QuickLink& q) {
  return 14.0f + 30.0f + 10.0f + std::max(textSize(q.title, 13.0f, 600).x, textSize(q.subtitle, 11.5f).x) + 14.0f + 2.0f + 1.0f;
}

void quickLinks(const std::vector<QuickLink>& links) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  // padding 10px 14px around a 30px thumb and two lines (13px*1.5 + 1 + 11.5px*1.5).
  const float textH = 13.0f * 1.5f + 1.0f + 11.5f * 1.5f;
  const float h = std::max(30.0f, textH) + 20.0f + 2.0f;
  float x = start.x, y = start.y;
  ImGui::PushID("##quick-links");
  for (size_t i = 0; i < links.size(); ++i) {
    const QuickLink& q = links[i];
    const float w = std::min(quickLinkWidth(q), avail);
    if (x > start.x && x + w > start.x + avail) {
      x = start.x;
      y += h + 10.0f;
    }
    const ImRect bb(ImVec2(x, y), ImVec2(x + w, y + h));
    ImGui::SetCursorScreenPos(bb.Min);
    ImGui::ItemSize(bb);
    const ImGuiID id = ImGui::GetID(static_cast<int>(i));
    ImGui::ItemAdd(bb, id);
    bool hovered = false, held = false;
    if (ImGui::ButtonBehavior(bb, id, &hovered, &held) && q.open) q.open();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawShadow(dl, bb.Min, bb.Max, t.radiusMd, t.shadowSm);
    dl->AddRectFilled(bb.Min, bb.Max, hovered ? t.surfaceHover : t.surface, t.radiusMd);
    dl->AddRect(bb.Min, bb.Max, t.border, t.radiusMd);
    const ImRect thumb(ImVec2(bb.Min.x + 15.0f, bb.Min.y + (h - 30.0f) * 0.5f),
                       ImVec2(bb.Min.x + 45.0f, bb.Min.y + (h - 30.0f) * 0.5f + 30.0f));
    dl->AddRectFilled(thumb.Min, thumb.Max, t.surfaceSunken, t.radiusSm);
    q.thumb(dl, thumb);
    const float tx = thumb.Max.x + 10.0f;
    const float tw = bb.Max.x - 15.0f - tx;
    const float ty = bb.Min.y + (h - textH) * 0.5f;
    drawText(dl, ImVec2(tx, ty), ellipsize(q.title, tw, 13.0f, 600), TextStyle{13.0f, 600, t.textPrimary});
    drawText(dl, ImVec2(tx, ty + 13.0f * 1.5f + 1.0f), ellipsize(q.subtitle, tw, 11.5f, 400),
             TextStyle{11.5f, 400, t.textTertiary});
    x += w + 10.0f;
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
    fillAccentGradient(dl, p, mx, t.radiusSm);
  else
    dl->AddRectFilled(p, mx, t.surfaceSunken, t.radiusSm);
  drawIcon(dl, achievements::categoryIcon(category), ImVec2(p.x + 6, p.y + 6), 16.0f,
           unlocked ? t.accentContrast : t.textTertiary);
  if (unlocked) achievements::drawCheckBadge(dl, ImVec2(p.x + 28 + 3 - 7, p.y + 28 + 3 - 7), 14.0f, 9.0f, 0.0f);
}

void recentAchievements(const std::vector<AchievementSummary>& list) {
  const Tokens& t = tokens();
  text("Recently unlocked", TextStyle{13.0f, 650, t.textPrimary});
  gap(10);
  for (size_t i = 0; i < list.size(); ++i) {
    if (i) gap(10);
    const AchievementSummary& a = list[i];
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImVec2 p = window->DC.CursorPos;
    const float textH = 12.5f * 1.5f + 1.0f + 11.0f * 1.5f;
    const float rowH = std::max(28.0f, textH);
    achievementIcon(window->DrawList, ImVec2(p.x, p.y + (rowH - 28.0f) * 0.5f), a.category, true);
    const float ty = p.y + (rowH - textH) * 0.5f;
    drawText(window->DrawList, ImVec2(p.x + 38.0f, ty), a.title, TextStyle{12.5f, 600, t.textPrimary});
    drawText(window->DrawList, ImVec2(p.x + 38.0f, ty + 12.5f * 1.5f + 1.0f), achievements::localeDate(a.unlockedAt.value_or(0)),
             TextStyle{11.0f, 400, t.textTertiary});
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, rowH));
  }
}

void closeAchievements(const std::vector<AchievementSummary>& list) {
  const Tokens& t = tokens();
  text("Almost there", TextStyle{13.0f, 650, t.textPrimary});
  gap(10);
  for (size_t i = 0; i < list.size(); ++i) {
    if (i) gap(10);
    const AchievementSummary& a = list[i];
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImDrawList* dl = window->DrawList;
    const ImVec2 p = window->DC.CursorPos;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float textH = 12.5f * 1.5f + 5.0f + 5.0f;
    const float rowH = std::max(28.0f, textH);
    achievementIcon(dl, ImVec2(p.x, p.y + (rowH - 28.0f) * 0.5f), a.category, false);
    const float tx = p.x + 38.0f;
    const float ty = p.y + (rowH - textH) * 0.5f;
    drawText(dl, ImVec2(tx, ty), ellipsize(a.title, avail - 38.0f, 12.5f, 600), TextStyle{12.5f, 600, t.textPrimary});
    const float trackY = ty + 12.5f * 1.5f + 5.0f;
    dl->AddRectFilled(ImVec2(tx, trackY), ImVec2(p.x + avail, trackY + 5.0f), t.surfaceSunken, 2.5f);
    const float pct = std::round(static_cast<float>(a.progress) * 100.0f) / 100.0f;
    if (pct > 0) fillAccentGradient(dl, ImVec2(tx, trackY), ImVec2(tx + (p.x + avail - tx) * pct, trackY + 5.0f), 2.5f);
    ImGui::Dummy(ImVec2(avail, rowH));
  }
}

// ---- Page ------------------------------------------------------------------------------------------

void drawHome(const Route&) {
  const Tokens& t = tokens();
  const HomeSummary* summary = stats::homeSummary();

  pageHeader("What are we doing today?", "", [] { liveClock(); });

  // .home__stats: three equal cards, gap 14, margin-bottom 24.
  auto statCard = [&](std::string value, std::string label) {
    return stats::GridCell{[value, label, &t] {
      text(value, TextStyle{22.0f, 650, t.textPrimary});
      gap(4);
      text(label, TextStyle{12.5f, 400, t.textSecondary});
    }};
  };
  stats::cardGrid("##home-stats", 3, 14.0f,
                  {statCard(formatDuration(summary ? static_cast<double>(summary->timerMsToday) : 0), "Tracked on timers today"),
                   statCard(formatDuration(summary ? static_cast<double>(summary->appMsToday) : 0), "Spent in apps today"),
                   statCard(std::to_string(summary ? summary->tasksCompletedToday : 0), "Tasks completed today")});
  gap(24);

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
                         const ImVec2 c = r.GetCenter();
                         const float w = textSize("✓", 14.0f).x;
                         drawText(dl, ImVec2(c.x - w * 0.5f, c.y - 14.0f * 0.75f), "✓", TextStyle{14.0f, 400, tokens().textTertiary});
                       },
                       [id = rp.projectId] { navigate("/todo/" + id); }});
    }
    for (const RecentNoteLink& note : summary->recentNotes) {
      const std::string id = note.id;
      links.push_back({note.title.empty() ? "Untitled note" : note.title, "Recent note",
                       [](ImDrawList* dl, ImRect r) {
                         drawIcon(dl, IconId::Note, ImVec2(r.Min.x + 6, r.Min.y + 6), 18.0f, tokens().textTertiary);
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
    gap(20);
    std::vector<stats::GridCell> cells;
    if (!summary->recentAchievements.empty())
      cells.push_back({[summary] { recentAchievements(summary->recentAchievements); }});
    if (!summary->closeAchievements.empty()) cells.push_back({[summary] { closeAchievements(summary->closeAchievements); }});
    stats::cardGrid("##home-achievements", 2, 14.0f, cells);
  }
}

SHIBA_SCREEN("home", drawHome);

}  // namespace
}  // namespace shiba::ui::home
