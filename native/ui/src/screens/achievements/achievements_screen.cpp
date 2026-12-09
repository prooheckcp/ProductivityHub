// pages/Achievements.tsx + Achievements.css.
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>

#include "../stats/stats_widgets.hpp"
#include "achievements_common.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::achievements {
namespace {

struct Section {
  AchievementCategory key;
  const char* title;
};
constexpr Section kSections[] = {
    {AchievementCategory::Timers, "Timers"},       {AchievementCategory::TimerUsage, "Timer Usage"},
    {AchievementCategory::Tasks, "Tasks"},         {AchievementCategory::Devtools, "Developer Tools"},
    {AchievementCategory::Coding, "Coding"},       {AchievementCategory::Games, "Gaming"},
    {AchievementCategory::Notes, "Notes"},         {AchievementCategory::NoteCells, "Note Cells"},
};

bool isDurationCategory(AchievementCategory c) {
  return c == AchievementCategory::Devtools || c == AchievementCategory::TimerUsage || c == AchievementCategory::Coding ||
         c == AchievementCategory::Games;
}

std::string formatAmount(AchievementCategory c, double value) {
  return isDurationCategory(c) ? formatDuration(value) : std::to_string(static_cast<long long>(std::floor(value + 0.5)));
}

// Theme names end in an emoji ("Sakura 🌸"); the UI fonts carry no colour
// emoji, so drop pictographs instead of drawing "?".
std::string withoutEmoji(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    const size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    uint32_t cp = len == 1 ? c : len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
    for (size_t k = 1; k < len && i + k < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    const bool emoji = cp >= 0x1F000 || (cp >= 0x2600 && cp <= 0x27BF) || (cp >= 0x2B00 && cp <= 0x2BFF) ||
                       cp == 0xFE0F || cp == 0x200D;
    if (!emoji) out.append(s, i, len);
    i += len;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// rewardFor: the theme an achievement unlocks, if any.
std::string rewardFor(const std::string& id) {
  for (const Gradient& g : gradients())
    if (g.unlockedBy == id) return withoutEmoji(g.name);
  return {};
}

void achievementCard(const AchievementSummary& a) {
  const Tokens& t = tokens();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  ImDrawList* dl = window->DrawList;
  const bool unlocked = a.unlockedAt.has_value();
  const ImVec2 start = window->DC.CursorPos;
  const float avail = ImGui::GetContentRegionAvail().x;
  // Locked cards keep their glass at full strength and mute the content instead
  // (opacity .6 on the whole card would wash the glass out).
  const int vtx = dl->VtxBuffer.Size;
  // Icon: 40px, radius md; accent fill once unlocked, with the check badge.
  const ImVec2 icoMax(start.x + 40, start.y + 40);
  if (unlocked) {
    fillAccentSheen(dl, start, icoMax, t.radiusMd);
  } else {
    dl->AddRectFilled(start, icoMax, t.fillSubtle, t.radiusMd);
    dl->AddRect(start, icoMax, t.hairline, t.radiusMd, 1.0f);
  }
  drawIcon(dl, categoryIcon(a.category), ImVec2(start.x + 10, start.y + 10), 20.0f, unlocked ? t.accentContrast : t.textTertiary);
  if (unlocked) drawCheckBadge(dl, ImVec2(start.x + 40 + 3 - 8, start.y + 40 + 3 - 8), 16.0f, 10.0f, 2.0f);

  // Body: flex 1 after a 12px gap.
  const float bx = start.x + 52.0f;
  const float bw = avail - 52.0f;
  ImGui::SetCursorScreenPos(ImVec2(bx, start.y));
  const float savedMax = window->ContentRegionRect.Max.x;
  ImGui::BeginGroup();
  TextStyle ts = t.type.subheading;
  ts.wrap = true;
  ts.wrapWidth = bw;
  text(a.title, ts);
  gap(space::x0_5);
  TextStyle ds = t.type.caption;
  ds.color = t.textSecondary;
  ds.lineHeight = 1.45f;
  ds.wrap = true;
  ds.wrapWidth = bw;
  text(a.description, ds);
  const std::string reward = rewardFor(a.id);
  if (!reward.empty()) {
    gap(space::x1_5);
    const std::string label = unlocked ? "Unlocked theme: " + reward : "Reward: unlocks the \"" + reward + "\" theme";
    const ImVec2 p = ImGui::GetCursorScreenPos();
    TextStyle rs = t.type.caption;
    rs.weight = 600;
    rs.color = t.accentText;
    rs.wrap = true;
    rs.wrapWidth = bw - 17.0f;
    const float lh = lineBox(rs);
    drawIcon(dl, IconId::Gift, ImVec2(p.x, std::round(p.y + (lh - 12.0f) * 0.5f)), 12.0f, t.accentText);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 17.0f, p.y));
    text(label, rs);
  }
  if (!unlocked) {
    gap(space::x3);
    const std::string label = formatAmount(a.category, static_cast<double>(std::min(a.current, a.threshold))) + " / " +
                              formatAmount(a.category, static_cast<double>(a.threshold));
    TextStyle ls = t.type.caption;
    ls.weight = 600;
    ls.tabular = true;
    const float lw = textSize(label, ls).x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float lh = lineBox(ls);
    const float trackW = bw - lw - space::x2;
    constexpr float kTrackH = 6.0f;
    const float ty = std::round(p.y + (lh - kTrackH) * 0.5f);
    dl->AddRectFilled(ImVec2(p.x, ty), ImVec2(p.x + trackW, ty + kTrackH), t.fillSubtle, kTrackH * 0.5f);
    const float pct = std::round(static_cast<float>(a.progress) * 100.0f) / 100.0f;
    if (pct > 0)
      fillAccentSheen(dl, ImVec2(p.x, ty), ImVec2(std::max(p.x + kTrackH, p.x + trackW * pct), ty + kTrackH), kTrackH * 0.5f);
    drawText(dl, ImVec2(std::round(p.x + trackW + space::x2), p.y), label, ls);
    ImGui::Dummy(ImVec2(bw, lh));
  } else {
    gap(space::x2);
    text("Unlocked " + localeDate(*a.unlockedAt), t.type.caption);
  }
  ImGui::EndGroup();
  window->ContentRegionRect.Max.x = savedMax;
  const float h = std::max(40.0f, ImGui::GetItemRectMax().y - start.y);
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, h));
  if (!unlocked) {
    // Muted, not transparent: text and icon at ~62%.
    for (int v = vtx; v < dl->VtxBuffer.Size; ++v) dl->VtxBuffer[v].col = withAlpha(dl->VtxBuffer[v].col, 0.62f);
  }
}

void drawAchievements(const Route&) {
  const Tokens& t = tokens();
  const AchievementProgress& p = progress();
  const std::vector<AchievementSummary> summaries = core::describeAchievements(p);
  pageHeader("Achievements", std::to_string(p.unlocked.size()) + " of " + std::to_string(core::achievementDefs().size()) +
                                 " unlocked.");
  for (const Section& section : kSections) {
    std::vector<const AchievementSummary*> items;
    for (const AchievementSummary& s : summaries)
      if (s.category == section.key) items.push_back(&s);
    if (items.empty()) continue;
    // .achievements-section__title: small caps. It sits on the wallpaper, which
    // can be busy (effect themes), so it gets a small chrome-glass pill.
    {
      ImGuiWindow* window = ImGui::GetCurrentWindow();
      const TextStyle& ls = t.type.label;
      const ImVec2 ts = textSize(section.title, ls);
      const ImVec2 p = window->DC.CursorPos;
      const float padX = space::x2 + space::x0_5, padY = space::x0_5;
      const ImVec2 mx(std::round(p.x + ts.x + 2 * padX), std::round(p.y + ts.y + 2 * padY));
      GlassStyle gs;
      gs.level = GlassLevel::Chrome;
      gs.rounding = (mx.y - p.y) * 0.5f;
      gs.shadow = false;
      glassPanel(window->DrawList, p, mx, gs);
      TextStyle lt = ls;
      lt.color = t.textSecondary;
      drawText(window->DrawList, ImVec2(p.x + padX, p.y + padY), section.title, lt);
      ImGui::Dummy(ImVec2(mx.x - p.x, mx.y - p.y));
    }
    gap(space::x2);
    // grid-template-columns: repeat(auto-fill, minmax(260px, 1fr)); gap 16px.
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>(std::floor((avail + space::x4) / (260.0f + space::x4))));
    std::vector<stats::GridCell> cells;
    for (const AchievementSummary* a : items) cells.push_back({[a] { achievementCard(*a); }});
    ImGui::PushID(static_cast<int>(section.key));
    stats::cardGrid("##grid", columns, space::x4, cells);
    ImGui::PopID();
    gap(space::x6);
  }
}

SHIBA_SCREEN("achievements", drawAchievements);

}  // namespace
}  // namespace shiba::ui::achievements
