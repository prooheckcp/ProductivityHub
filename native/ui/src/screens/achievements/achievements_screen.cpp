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
  // Icon: 40px, radius md; accent gradient once unlocked, with the check badge.
  const ImVec2 icoMax(start.x + 40, start.y + 40);
  if (unlocked)
    fillAccentGradient(dl, start, icoMax, t.radiusMd);
  else
    dl->AddRectFilled(start, icoMax, t.surfaceSunken, t.radiusMd);
  drawIcon(dl, categoryIcon(a.category), ImVec2(start.x + 10, start.y + 10), 20.0f, unlocked ? t.accentContrast : t.textTertiary);
  if (unlocked) drawCheckBadge(dl, ImVec2(start.x + 40 + 3 - 8, start.y + 40 + 3 - 8), 16.0f, 10.0f, 2.0f);

  // Body: flex 1 after a 12px gap.
  const float bx = start.x + 52.0f;
  const float bw = avail - 52.0f;
  ImGui::SetCursorScreenPos(ImVec2(bx, start.y));
  const float savedMax = window->ContentRegionRect.Max.x;
  ImGui::BeginGroup();
  text(a.title, TextStyle{13.5f, 650, t.textPrimary, 1.5f, true, bw});
  gap(2);
  text(a.description, TextStyle{12.0f, 400, t.textSecondary, 1.5f, true, bw});
  const std::string reward = rewardFor(a.id);
  if (!reward.empty()) {
    gap(6);
    const std::string label = unlocked ? "Unlocked theme: " + reward : "Reward: unlocks the \"" + reward + "\" theme";
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float lh = 11.5f * 1.5f;
    drawIcon(dl, IconId::Gift, ImVec2(p.x, p.y + (lh - 12.0f) * 0.5f), 12.0f, t.accent);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 17.0f, p.y));
    text(label, TextStyle{11.5f, 600, t.accent, 1.5f, true, bw - 17.0f});
  }
  if (!unlocked) {
    gap(10);
    const std::string label = formatAmount(a.category, static_cast<double>(std::min(a.current, a.threshold))) + " / " +
                              formatAmount(a.category, static_cast<double>(a.threshold));
    const float lw = textSize(label, 11.0f, 600).x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float lh = 11.0f * 1.5f;
    const float trackW = bw - lw - 8.0f;
    const float ty = p.y + (lh - 6.0f) * 0.5f;
    dl->AddRectFilled(ImVec2(p.x, ty), ImVec2(p.x + trackW, ty + 6.0f), t.surfaceSunken, 3.0f);
    const float pct = std::round(static_cast<float>(a.progress) * 100.0f) / 100.0f;
    if (pct > 0) fillAccentGradient(dl, ImVec2(p.x, ty), ImVec2(p.x + trackW * pct, ty + 6.0f), 3.0f);
    drawText(dl, ImVec2(p.x + trackW + 8.0f, p.y), label, TextStyle{11.0f, 600, t.textTertiary});
    ImGui::Dummy(ImVec2(bw, lh));
  } else {
    gap(8);
    text("Unlocked " + localeDate(*a.unlockedAt), TextStyle{11.5f, 400, t.textTertiary});
  }
  ImGui::EndGroup();
  window->ContentRegionRect.Max.x = savedMax;
  const float h = std::max(40.0f, ImGui::GetItemRectMax().y - start.y);
  ImGui::SetCursorScreenPos(start);
  ImGui::Dummy(ImVec2(avail, h));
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
    // .achievements-section__title: 13px / 650, uppercase, tertiary, margin-bottom 10.
    std::string title = section.title;
    std::transform(title.begin(), title.end(), title.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    text(title, TextStyle{13.0f, 650, t.textTertiary});
    gap(10);
    // grid-template-columns: repeat(auto-fill, minmax(260px, 1fr)); gap 14px.
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>(std::floor((avail + 14.0f) / (260.0f + 14.0f))));
    std::vector<stats::GridCell> cells;
    for (const AchievementSummary* a : items) cells.push_back({[a] { achievementCard(*a); }, a->unlockedAt ? 1.0f : 0.6f});
    ImGui::PushID(static_cast<int>(section.key));
    stats::cardGrid("##grid", columns, 14.0f, cells);
    ImGui::PopID();
    gap(22);
  }
}

SHIBA_SCREEN("achievements", drawAchievements);

}  // namespace
}  // namespace shiba::ui::achievements
