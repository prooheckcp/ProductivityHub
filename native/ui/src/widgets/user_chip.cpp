#include "shiba/ui/widgets/user_chip.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// Splits UTF-8 into codepoint strings.
std::vector<std::string> codepoints(std::string_view s) {
  std::vector<std::string> out;
  for (size_t i = 0; i < s.size();) {
    size_t n = 1;
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c >= 0xF0) n = 4;
    else if (c >= 0xE0) n = 3;
    else if (c >= 0xC0) n = 2;
    out.emplace_back(s.substr(i, n));
    i += n;
  }
  return out;
}

std::string upper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// initials(): first letters of the first two words, else the first two letters.
std::string initials(const std::string& name) {
  std::vector<std::string> parts;
  std::string cur;
  for (char c : name) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      if (!cur.empty()) parts.push_back(cur), cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) parts.push_back(cur);
  if (parts.size() > 1) return upper(codepoints(parts[0])[0] + codepoints(parts[1])[0]);
  const auto cps = codepoints(name);
  std::string out;
  for (size_t i = 0; i < cps.size() && i < 2; ++i) out += cps[i];
  return upper(out);
}

bool g_open = false;

bool menuItem(const char* id, IconId icon, const char* label, bool danger, float width) {
  const Tokens& t = tokens();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float h = 8.0f * 2 + 13.0f * 1.5f;  // padding 8px 10px, 13px text
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, h));
  const bool hovered = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float ht = tween(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 100, Ease::Ease);
  if (ht > 0) dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), detail::styleAlpha(withAlpha(danger ? t.dangerSoft : t.fillHover, ht * (danger ? 1.0f : 1.4f))), t.radiusSm);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const ImU32 col = detail::styleAlpha(danger ? t.danger : t.textPrimary);
  drawIcon(dl, icon, ImVec2(p.x + 10.0f, p.y + (h - 15.0f) * 0.5f), 15.0f, col);
  drawText(dl, ImVec2(p.x + 10.0f + 15.0f + 8.0f, p.y + 8.0f), label, TextStyle{13.0f, 500, col, 1.5f});
  return clicked;
}

}  // namespace

void userChip() {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const UserChipInfo& user = app().user;
  const float w = ImGui::GetContentRegionAvail().x;
  const ImVec2 top = window->DC.CursorPos;
  ImDrawList* dl = window->DrawList;
  const Tokens& t = tokens();
  // .user-chip: margin-top 10px, padding-top 10px, hairline above.
  dl->AddLine(ImVec2(top.x + 4, top.y + 10.0f + 0.5f), ImVec2(top.x + w - 4, top.y + 10.0f + 0.5f), t.hairline);
  const ImVec2 bpos(top.x, top.y + 10.0f + 1.0f + 10.0f);
  const float bh = 6.0f * 2 + 32.0f;
  ImGui::SetCursorScreenPos(bpos);
  const ImGuiID id = ImGui::GetID("##user-chip");
  const bool clicked = ImGui::InvisibleButton("##user-chip", ImVec2(w, bh));
  const bool hovered = ImGui::IsItemHovered();
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const float ht = tween(id, hovered || g_open ? 1.0f : 0.0f, 140, Ease::Ease);
  if (ht > 0) dl->AddRectFilled(bpos, ImVec2(bpos.x + w, bpos.y + bh), withAlpha(t.fillHover, 1.3f * ht), 10.0f);
  // Avatar: 32px circle.
  const ImVec2 amin(bpos.x + 8.0f, bpos.y + 6.0f), amax(amin.x + 32, amin.y + 32);
  const ImVec2 ac((amin.x + amax.x) * 0.5f, (amin.y + amax.y) * 0.5f);
  dl->AddCircleFilled(ac, 16.0f, t.accentSoftHover, 48);
  if (user.avatar) {
    drawImage(dl, *user.avatar, amin, amax, ImageFit::Cover, 16.0f);
  } else {
    const std::string ini = initials(user.name);
    const ImVec2 sz = textSize(ini, 12.0f, 700);
    drawText(dl, ImVec2(ac.x - sz.x * 0.5f, ac.y - 12.0f * 1.5f * 0.5f), ini, TextStyle{12.0f, 700, t.accentSoftText, 1.5f});
  }
  // Labels: name 13px/600, subtitle 11.5px tertiary, both ellipsised.
  const float lx = amax.x + 10.0f, lw = bpos.x + w - 8.0f - lx;
  const float nameH = 13.0f * 1.5f, subH = user.subtitle.empty() ? 0.0f : 11.0f * 1.5f;
  const float ly = bpos.y + (bh - nameH - subH) * 0.5f;
  drawText(dl, ImVec2(lx, ly), ellipsize(user.name, lw, 13.0f, 600), TextStyle{13.0f, 600, t.textPrimary, 1.5f});
  if (!user.subtitle.empty())
    drawText(dl, ImVec2(lx, ly + nameH), ellipsize(user.subtitle, lw, 11.5f, 400), TextStyle{11.5f, 400, t.textTertiary, 1.4f});

  if (clicked) {
    g_open = !g_open;
    if (g_open) ImGui::OpenPopup("##user-chip-menu");
  }
  // The menu sits above the chip: bottom = chip top - 6px, same width.
  const float itemH = 8.0f * 2 + 13.0f * 1.5f;
  const float menuH = 6.0f * 2 + itemH * 2 + 2.0f + 2.0f;
  detail::PanelStyle ps;
  ps.width = w;
  ps.padding = ImVec2(6, 6);
  ps.rounding = 12.0f;
  if (detail::beginPanelPopup("##user-chip-menu", ImVec2(top.x, top.y + 10.0f - 6.0f - menuH), ps)) {
    const float iw = w - 2 - 12;
    if (menuItem("##account", IconId::Settings, "Account settings", false, iw)) {
      g_open = false;
      ImGui::CloseCurrentPopup();
      navigate("/settings");
    }
    ImGui::Dummy(ImVec2(0, 2));
    if (menuItem("##auth", user.isGuest ? IconId::User : IconId::LogOut, user.isGuest ? "Sign in" : "Log out", !user.isGuest, iw)) {
      g_open = false;
      ImGui::CloseCurrentPopup();
      if (user.isGuest) {
        if (app().onSignIn) app().onSignIn();
      } else if (app().onSignOut) {
        app().onSignOut();
      }
    }
    detail::endPanelPopup();
  } else if (g_open && !clicked) {
    g_open = false;  // closed by an outside click or Escape
  }
  ImGui::SetCursorScreenPos(top);
  ImGui::Dummy(ImVec2(w, 10.0f + 1.0f + 10.0f + bh));
}

}  // namespace shiba::ui
