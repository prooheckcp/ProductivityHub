#include "shiba/ui/widgets/sidebar.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "shiba/ui/widgets/user_chip.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// Sidebar.css, measured inside the floating panel (the panel starts 10px down;
// the macOS traffic lights sit at y 18-34, the brand row starts 14px below).
constexpr float kPadX = 12.0f, kPadTop = 34.0f, kPadBottom = 10.0f;
constexpr float kLinkPadX = 10.0f, kLinkPadY = 8.0f, kLinkIcon = 18.0f, kLinkGap = 10.0f, kLinkFont = 13.5f;
constexpr float kSubIndent = 34.0f, kSubPadX = 10.0f, kSubPadY = 6.0f, kSubIcon = 14.0f, kSubGap = 8.0f, kSubFont = 12.5f;
constexpr float kLinkH = kLinkPadY * 2 + kLinkFont * 1.5f;  // 36.25
constexpr float kSubH = kSubPadY * 2 + kSubFont * 1.5f;     // 30.75

std::map<std::string, bool> g_manuallyToggled;

// ---- Icon hover animations (Sidebar.css keyframes) ------------------------------

struct Key {
  float at;
  float ty = 0, rot = 0, sx = 1, sy = 1;
};

struct AnimDef {
  float durationMs;
  Ease ease;
  ImVec2 origin;  // transform-origin as a fraction of the icon box
  std::vector<Key> keys;
};

const AnimDef* animDef(NavAnim a) {
  static const AnimDef bob{520, Ease::EaseInOut, {0.5f, 0.5f}, {{0.3f, -3}, {0.6f, 1}, {1.0f, 0}}};
  static const AnimDef spin{600, Ease::Linear, {0.5f, 0.5f}, {{1.0f, 0, 360}}};
  static const AnimDef wobble{500, Ease::EaseInOut, {0.5f, 0.5f},
                              {{0.15f, 0, -14}, {0.35f, 0, 12}, {0.55f, 0, -8}, {0.75f, 0, 5}, {1.0f, 0, 0}}};
  static const AnimDef pop{380, Ease::Overshoot, {0.5f, 0.5f}, {{0.4f, 0, 0, 1.22f, 1.22f}, {1.0f, 0, 0, 1, 1}}};
  static const AnimDef tilt{420, Ease::EaseInOut, {0.5f, 0.5f},
                            {{0.35f, 0, -12, 1.08f, 1.08f}, {0.7f, 0, 6, 1.04f, 1.04f}, {1.0f, 0, 0, 1, 1}}};
  static const AnimDef swing{620, Ease::EaseInOut, {0.5f, 0.0f}, {{0.2f, 0, 12}, {0.45f, 0, -9}, {0.7f, 0, 5}, {1.0f, 0, 0}}};
  static const AnimDef grow{460, Ease::EaseOut, {0.5f, 1.0f}, {{0.45f, 0, 0, 0.94f, 1.28f}, {1.0f, 0, 0, 1, 1}}};
  switch (a) {
    case NavAnim::Bob: return &bob;
    case NavAnim::Spin: return &spin;
    case NavAnim::Wobble: return &wobble;
    case NavAnim::Pop: return &pop;
    case NavAnim::Tilt: return &tilt;
    case NavAnim::Swing: return &swing;
    case NavAnim::Grow: return &grow;
    case NavAnim::None: return nullptr;
  }
  return nullptr;
}

// Keyframe interpolation: the timing function applies per keyframe interval.
Key sample(const AnimDef& d, float p) {
  Key prev{0.0f};
  for (const Key& k : d.keys) {
    if (p <= k.at) {
      const float span = k.at - prev.at;
      const float e = ease(d.ease, span > 0 ? (p - prev.at) / span : 1.0f);
      return Key{p, prev.ty + (k.ty - prev.ty) * e, prev.rot + (k.rot - prev.rot) * e, prev.sx + (k.sx - prev.sx) * e,
                 prev.sy + (k.sy - prev.sy) * e};
    }
    prev = k;
  }
  return Key{1.0f};
}

void drawNavIcon(ImDrawList* dl, ImGuiID id, IconId icon, ImVec2 pos, float size, ImU32 color, NavAnim anim, bool hovered) {
  const AnimDef* def = animDef(anim);
  const float p = def ? oneShot(id, hovered, def->durationMs) : -1.0f;
  const int v0 = dl->VtxBuffer.Size;
  drawIcon(dl, icon, pos, size, color);
  if (p < 0 || def == nullptr) return;
  const Key k = sample(*def, p);
  const ImVec2 origin(pos.x + size * def->origin.x, pos.y + size * def->origin.y);
  // transform: rotate(r) scale(s) applies the scale first.
  if (k.sx != 1 || k.sy != 1) scaleVertices(dl, v0, origin, ImVec2(k.sx, k.sy));
  if (k.rot != 0) rotateVertices(dl, v0, origin, k.rot * IM_PI / 180.0f);
  if (k.ty != 0) translateVertices(dl, v0, ImVec2(0, k.ty));
}

// ---- Links ---------------------------------------------------------------------------

struct LinkResult {
  bool clicked = false;
  bool chevronClicked = false;
};

LinkResult navLink(const char* key, IconId icon, const std::string& label, bool active, NavAnim anim, bool sub,
                   int chevronState /* -1 none, 0 closed, 1 open */) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  const ImGuiID id = window->GetID(key);
  const float w = ImGui::GetContentRegionAvail().x;
  const float h = sub ? kSubH : kLinkH;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  LinkResult r;
  if (!ImGui::ItemAdd(bb, id)) return r;
  bool hovered = false, held = false;
  r.clicked = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImDrawList* dl = window->DrawList;
  // Active: soft accent pill, accent icon. Hover: neutral pill. 140ms.
  const Tokens& t = tokens();
  const float hoverT = tween(id, hovered && !active ? 1.0f : 0.0f, 140, Ease::Ease);
  const float activeT = tween(id + 3, active ? 1.0f : 0.0f, 160, Ease::Ease);
  const float pressT = tween(id + 4, held ? 1.0f : 0.0f, 90, Ease::EaseOut);
  const float rr = sub ? 8.0f : 9.0f;
  if (hoverT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillHover, hoverT * 1.3f), rr);
  if (activeT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.accentSoft, activeT), rr);
  if (pressT > 0) dl->AddRectFilled(bb.Min, bb.Max, withAlpha(t.fillPressed, pressT), rr);
  const ImU32 col = detail::lerpColor(detail::lerpColor(t.textSecondary, t.textPrimary, hoverT), t.textPrimary, activeT);
  const ImU32 iconCol = detail::lerpColor(detail::lerpColor(t.textTertiary, t.textSecondary, hoverT), t.accentSoftText, activeT);
  const float padX = sub ? kSubPadX : kLinkPadX, padY = sub ? kSubPadY : kLinkPadY;
  const float iconSz = sub ? kSubIcon : kLinkIcon, gap = sub ? kSubGap : kLinkGap, fs = sub ? kSubFont : kLinkFont;
  const float lineH = fs * 1.5f;
  float x = bb.Min.x + padX;
  drawNavIcon(dl, id + 1, icon, ImVec2(x, bb.Min.y + padY + (lineH - iconSz) * 0.5f), iconSz, iconCol, anim, hovered);
  x += iconSz + gap;
  float textMaxX = bb.Max.x - padX;
  if (chevronState >= 0) textMaxX -= 13.0f + gap;
  const int weight = active ? 600 : 500;
  drawText(dl, ImVec2(x, bb.Min.y + padY), ellipsize(label, textMaxX - x, fs, weight), TextStyle{fs, weight, col, 1.5f});
  if (chevronState >= 0) {
    // .sidebar__chevron: margin-left auto, 13px, rotates 180deg when open (140ms).
    const ImVec2 cpos(bb.Max.x - padX - 13.0f, bb.Min.y + padY + (lineH - 13.0f) * 0.5f);
    const float rot = tween(id + 2, chevronState == 1 ? 1.0f : 0.0f, 140, Ease::Ease);
    const int v0 = dl->VtxBuffer.Size;
    drawIcon(dl, IconId::ChevronDown, cpos, 13.0f, t.textTertiary);
    if (rot > 0) rotateVertices(dl, v0, ImVec2(cpos.x + 6.5f, cpos.y + 6.5f), rot * IM_PI);
    const ImRect chev(cpos, ImVec2(cpos.x + 13.0f, cpos.y + 13.0f));
    if (r.clicked && chev.Contains(ImGui::GetIO().MousePos)) {
      r.chevronClicked = true;
      r.clicked = false;
    }
  }
  return r;
}

void navList(const std::vector<NavItem>& items) {
  const std::string& path = currentRoute().path;
  for (size_t i = 0; i < items.size(); ++i) {
    const NavItem& item = items[i];
    if (i > 0) gap(2);  // gap: 2px
    // A child can live outside its parent's path prefix (Time Tracker sits
    // under Alarms & Timers), so the section matches on child paths too.
    bool sectionActive;
    if (std::string_view(item.path) == "/") {
      sectionActive = path == "/";
    } else {
      sectionActive = path.rfind(item.path, 0) == 0;
      for (const NavChild& c : item.children) sectionActive = sectionActive || path.rfind(c.path, 0) == 0;
    }
    const std::string label = tr(item.labelKey);
    if (!item.children.empty()) {
      auto manual = g_manuallyToggled.find(item.path);
      const bool expanded = manual != g_manuallyToggled.end() ? manual->second : sectionActive;
      const LinkResult r = navLink(item.path, item.icon, label, sectionActive, item.anim, false, expanded ? 1 : 0);
      if (r.chevronClicked) {
        g_manuallyToggled[item.path] = !expanded;
        requestRedraw();
      } else if (r.clicked) {
        g_manuallyToggled[item.path] = true;
        navigate(item.children.front().path);
      }
      if (expanded) {
        // .sidebar__sublist: margin 2px 0 4px; padding-left 34px; gap 1px.
        gap(2);
        ImGui::Indent(kSubIndent);
        for (size_t c = 0; c < item.children.size(); ++c) {
          const NavChild& child = item.children[c];
          if (c > 0) gap(1);
          const std::string key = std::string(item.path) + ">" + child.path;
          if (navLink(key.c_str(), child.icon, tr(child.labelKey), isPathActive(child.path), child.anim, true, -1).clicked)
            navigate(child.path);
        }
        ImGui::Unindent(kSubIndent);
        gap(4);
      }
    } else {
      const bool active = isPathActive(item.path, std::string_view(item.path) == "/");
      if (navLink(item.path, item.icon, label, active, item.anim, false, -1).clicked) navigate(item.path);
    }
  }
  gap(4);  // padding-bottom: 4px
}

}  // namespace

void sidebar(float height) {
  const float panelH = std::max(0.0f, height - 2 * kSidebarInset);
  const ImVec2 O(kSidebarInset, kSidebarInset);  // panel origin
  ImGui::SetNextWindowPos(O);
  ImGui::SetNextWindowSize(ImVec2(kSidebarWidth, panelH));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##sidebar", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoNav);
  ImGui::PopStyleVar();
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  {
    // The window clips at its own rectangle; the panel's shadow reaches past it.
    dl->PushClipRectFullScreen();
    GlassStyle gs;
    gs.level = GlassLevel::Chrome;
    gs.rounding = t.radiusLg;
    glassPanel(dl, O, ImVec2(O.x + kSidebarWidth, O.y + panelH), gs);
    dl->PopClipRect();
  }

  const float innerW = kSidebarWidth - 2 * kPadX;
  // ---- Top: brand + collapse (padding 4px 6px 24px 10px) ----
  {
    const ImVec2 row(O.x + kPadX + 10.0f, O.y + kPadTop + 4.0f);
    const float rowH = 28.0f;
    if (auto logo = image(ImageId::Logo)) {
      const ImVec2 lmin(row.x, row.y + (rowH - 26.0f) * 0.5f);
      drawImage(dl, *logo, lmin, ImVec2(lmin.x + 26, lmin.y + 26), ImageFit::Cover, 8.0f);
    }
    if (auto name = image(ImageId::LogoText)) {
      const float h = 18.0f, w = h * name->size().x / name->size().y;
      const ImVec2 nmin(row.x + 26 + 10, row.y + (rowH - h) * 0.5f);
      drawImage(dl, *name, nmin, ImVec2(nmin.x + w, nmin.y + h), ImageFit::Fill);
    }
    // The brand links home.
    ImGui::SetCursorScreenPos(row);
    if (ImGui::InvisibleButton("##brand", ImVec2(26 + 10 + 90, rowH))) navigate("/");
    markNoDrag();
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::SetCursorScreenPos(ImVec2(O.x + kPadX + innerW - 6.0f - 28.0f, row.y));
    ImGui::PushID("##collapse");
    const ImGuiID cid = ImGui::GetID("btn");
    const bool clicked = ImGui::InvisibleButton("btn", ImVec2(28, 28));
    markNoDrag();
    const bool hov = ImGui::IsItemHovered();
    ImGui::PopID();
    const float ht = tween(cid, hov ? 1.0f : 0.0f, 120, Ease::Ease);
    const ImVec2 cmin = ImGui::GetItemRectMin();
    if (ht > 0) dl->AddRectFilled(cmin, ImVec2(cmin.x + 28, cmin.y + 28), withAlpha(t.fillHover, 1.3f * ht), 8.0f);
    drawIcon(dl, IconId::Sidebar, ImVec2(cmin.x + 6, cmin.y + 6), 16.0f, detail::lerpColor(t.textTertiary, t.textPrimary, ht));
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (clicked) {
      app().sidebarCollapsed = true;
      requestRedraw();
    }
    tooltip(trc("nav.hideSidebar"));
  }

  // ---- Bottom blocks, measured from the bottom up ----
  const float chipH = 10.0f + 1.0f + 10.0f + (6.0f * 2 + 32.0f);  // margin + border + padding + button
  const float secondaryH = 1.0f + 12.0f + kLinkH + 4.0f;          // border + padding-top + link + list padding
  const float listTop = O.y + kPadTop + 4.0f + 28.0f + 24.0f;
  const float listBottom = O.y + panelH - kPadBottom - chipH - secondaryH;

  // ---- Main list: takes the free space and scrolls internally ----
  ImGui::SetCursorScreenPos(ImVec2(O.x + kPadX, listTop));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.0f);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, withAlpha(t.textTertiary, 0.35f));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, withAlpha(t.textTertiary, 0.55f));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, withAlpha(t.textTertiary, 0.55f));
  ImGui::BeginChild("##nav", ImVec2(innerW, std::max(0.0f, listBottom - listTop)), ImGuiChildFlags_None, ImGuiWindowFlags_NoNav);
  navList(navItems());
  ImGui::EndChild();
  markNoDrag();
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar();

  // ---- Secondary (Settings), hairline above ----
  dl->AddLine(ImVec2(O.x + kPadX + 4, listBottom + 0.5f), ImVec2(O.x + kPadX + innerW - 4, listBottom + 0.5f), t.hairline);
  ImGui::SetCursorScreenPos(ImVec2(O.x + kPadX, listBottom + 1.0f + 12.0f));
  ImGui::BeginChild("##nav2", ImVec2(innerW, kLinkH + 4.0f), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
  navList(secondaryNavItems());
  ImGui::EndChild();
  markNoDrag();

  // ---- UserChip ----
  ImGui::SetCursorScreenPos(ImVec2(O.x + kPadX, O.y + panelH - kPadBottom - chipH));
  ImGui::PushItemWidth(innerW);
  ImGui::BeginGroup();
  ImGuiWindow* win = ImGui::GetCurrentWindow();
  const float savedMax = win->ContentRegionRect.Max.x;
  win->ContentRegionRect.Max.x = O.x + kPadX + innerW;
  userChip();
  win->ContentRegionRect.Max.x = savedMax;
  ImGui::EndGroup();
  markNoDrag();
  ImGui::PopItemWidth();
  ImGui::End();
}

}  // namespace shiba::ui
