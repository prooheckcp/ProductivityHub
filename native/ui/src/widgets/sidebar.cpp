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

// A floating panel of frosted glass, 8px inside the window's left edge. The
// macOS traffic lights sit at x 19-73, y 18-34 on its first row, with the
// collapse button at the other end; the brand follows below.
constexpr float kPadX = 8.0f, kToolY = 13.0f, kBrandY = 48.0f, kBrandH = 30.0f, kPadBottom = 8.0f;
constexpr float kLinkPadX = 6.0f, kTile = 22.0f, kTileIcon = 13.0f, kLinkGap = 10.0f, kLinkFont = 13.0f, kLinkH = 32.0f;
constexpr float kSubFont = 12.5f, kSubH = 27.0f;
constexpr float kChevron = 12.0f;
constexpr float kRowRadius = 8.0f, kTileRadius = 6.5f, kPanelRadius = 14.0f;
constexpr float kSectionGap = 14.0f, kSectionFont = 11.0f;
constexpr float kFooterH = 44.0f;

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

// Text on the see-through panel: the solid greys of the cards would sink into a
// colourful background, so the quieter levels are the ink itself, thinned.
ImU32 quietInk() { return setAlpha(tokens().ink, tokens().dark ? 0.62f : 0.60f); }
ImU32 softInk() { return setAlpha(tokens().ink, tokens().dark ? 0.78f : 0.74f); }

ImU32 tileColor(unsigned rgb) { return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255); }

// The coloured square behind a page's icon: tinted at rest, solid when active.
void drawTile(ImDrawList* dl, ImGuiID id, IconId icon, ImVec2 pos, ImU32 color, float activeT, float hoverT, NavAnim anim, bool hovered) {
  const Tokens& t = tokens();
  const ImVec2 max(pos.x + kTile, pos.y + kTile);
  dl->AddRectFilled(pos, max, withAlpha(color, (t.dark ? 0.20f : 0.15f) + 0.08f * hoverT), kTileRadius);
  if (activeT > 0) {
    const ImU32 top = withAlpha(mix(IM_COL32_WHITE, color, 0.16f), activeT);
    fillRoundedGradient(dl, pos, max, kTileRadius, 180.0f, top, withAlpha(color, activeT));
  }
  // The icon at rest keeps the tile's hue, pushed away from the panel's tone.
  const ImU32 rest = t.dark ? mix(IM_COL32_WHITE, color, 0.30f) : mix(IM_COL32_BLACK, color, 0.18f);
  const float o = (kTile - kTileIcon) * 0.5f;
  drawNavIcon(dl, id, icon, ImVec2(pos.x + o, pos.y + o), kTileIcon, detail::lerpColor(rest, IM_COL32_WHITE, activeT), anim, hovered);
}

struct RowState {
  bool clicked = false, hovered = false;
  float hoverT = 0, activeT = 0;
  ImRect bb;
  ImGuiID id = 0;
};

// A row's behaviour and its background pill.
bool navRow(const char* key, float height, bool active, bool filled, RowState* s) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  s->id = window->GetID(key);
  const ImVec2 p = window->DC.CursorPos;
  s->bb = ImRect(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + height));
  ImGui::ItemSize(s->bb);
  if (!ImGui::ItemAdd(s->bb, s->id)) return false;
  bool held = false;
  s->clicked = ImGui::ButtonBehavior(s->bb, s->id, &s->hovered, &held);
  if (s->hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const Tokens& t = tokens();
  ImDrawList* dl = window->DrawList;
  s->hoverT = tween(s->id, s->hovered && !(active && filled) ? 1.0f : 0.0f, 140, Ease::Ease);
  s->activeT = tween(s->id + 3, active ? 1.0f : 0.0f, 160, Ease::Ease);
  const float fillT = tween(s->id + 5, active && filled ? 1.0f : 0.0f, 160, Ease::Ease);
  const float pressT = tween(s->id + 4, held ? 1.0f : 0.0f, 90, Ease::EaseOut);
  if (s->hoverT > 0) dl->AddRectFilled(s->bb.Min, s->bb.Max, withAlpha(t.fillHover, s->hoverT * 1.3f), kRowRadius);
  if (fillT > 0) {
    // The selected page: a raised pill, lighter than the panel on both tones.
    dl->AddRectFilled(s->bb.Min, s->bb.Max, withAlpha(t.dark ? rgba(255, 255, 255, 0.11f) : rgba(255, 255, 255, 0.85f), fillT), kRowRadius);
    dl->AddRect(s->bb.Min, s->bb.Max, withAlpha(t.dark ? rgba(255, 255, 255, 0.08f) : rgba(0, 0, 0, 0.07f), fillT), kRowRadius, 1.0f);
  }
  if (pressT > 0) dl->AddRectFilled(s->bb.Min, s->bb.Max, withAlpha(t.fillPressed, pressT), kRowRadius);
  return true;
}

LinkResult navLink(const NavItem& item, const std::string& label, bool active, int chevronState /* -1 none, 0 closed, 1 open */,
                   bool filled) {
  LinkResult r;
  RowState s;
  if (!navRow(item.path, kLinkH, active, filled, &s)) return r;
  r.clicked = s.clicked;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const Tokens& t = tokens();
  const ImRect& bb = s.bb;
  drawTile(dl, s.id + 1, item.icon, ImVec2(bb.Min.x + kLinkPadX, bb.Min.y + (kLinkH - kTile) * 0.5f), tileColor(item.rgb), s.activeT,
           s.hoverT, item.anim, s.hovered);
  const float x = bb.Min.x + kLinkPadX + kTile + kLinkGap;
  float textMaxX = bb.Max.x - kLinkPadX;
  if (chevronState >= 0) textMaxX -= kChevron + 8.0f;
  const int weight = active ? 600 : 500;
  const ImU32 col = detail::lerpColor(softInk(), t.textPrimary, std::max(s.activeT, s.hoverT));
  drawText(dl, ImVec2(x, std::round(bb.Min.y + (kLinkH - kLinkFont * 1.5f) * 0.5f)), ellipsize(label, textMaxX - x, kLinkFont, weight),
           TextStyle{kLinkFont, weight, col, 1.5f});
  if (chevronState >= 0) {
    // Points right when closed, down when open (140ms).
    const ImVec2 cpos(bb.Max.x - kLinkPadX - kChevron - 2.0f, std::round(bb.Min.y + (kLinkH - kChevron) * 0.5f));
    const float open = tween(s.id + 2, chevronState == 1 ? 1.0f : 0.0f, 140, Ease::Ease);
    const int v0 = dl->VtxBuffer.Size;
    drawIcon(dl, IconId::ChevronDown, cpos, kChevron, quietInk());
    if (open < 1) rotateVertices(dl, v0, ImVec2(cpos.x + kChevron * 0.5f, cpos.y + kChevron * 0.5f), (open - 1.0f) * IM_PI * 0.5f);
    // The hit area is a little larger than the glyph (the whole right end of the row).
    const ImRect chev(ImVec2(cpos.x - 6.0f, bb.Min.y), ImVec2(bb.Max.x, bb.Max.y));
    if (r.clicked && chev.Contains(ImGui::GetIO().MousePos)) {
      r.chevronClicked = true;
      r.clicked = false;
    }
  }
  return r;
}

// A child page: text on a guide line that hangs from the parent's tile. The
// current one lights up its piece of the line in the parent's colour.
bool subLink(const char* key, const std::string& label, bool active, ImU32 color) {
  const float lineX = ImGui::GetCursorScreenPos().x + kLinkPadX + kTile * 0.5f;
  const float indent = kLinkPadX + kTile + kLinkGap - 8.0f;
  ImGui::Indent(indent);
  RowState s;
  const bool shown = navRow(key, kSubH, active, true, &s);
  ImGui::Unindent(indent);
  if (!shown) return false;
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(ImVec2(lineX - 0.5f, s.bb.Min.y - 1), ImVec2(lineX + 0.5f, s.bb.Max.y), t.borderHover);
  if (s.activeT > 0)
    dl->AddRectFilled(ImVec2(lineX - 1.5f, s.bb.Min.y + 5), ImVec2(lineX + 1.5f, s.bb.Max.y - 5), withAlpha(color, s.activeT), 1.5f);
  const int weight = active ? 600 : 450;
  drawText(dl, ImVec2(s.bb.Min.x + 8.0f, std::round(s.bb.Min.y + (kSubH - kSubFont * 1.5f) * 0.5f)),
           ellipsize(label, s.bb.GetWidth() - 16.0f, kSubFont, weight),
           TextStyle{kSubFont, weight, detail::lerpColor(softInk(), t.textPrimary, std::max(s.activeT, s.hoverT)), 1.5f});
  return s.clicked;
}

void sectionLabel(const std::string& label) {
  gap(kSectionGap);
  const ImVec2 p = ImGui::GetCursorScreenPos();
  drawText(ImGui::GetWindowDrawList(), ImVec2(p.x + kLinkPadX + 2.0f, p.y), label,
           TextStyle{kSectionFont, 600, quietInk(), 1.4f});
  ImGui::Dummy(ImVec2(1, kSectionFont * 1.4f + 4.0f));
}

void navList(const std::vector<NavItem>& items) {
  for (size_t i = 0; i < items.size(); ++i) {
    const NavItem& item = items[i];
    if (item.section != nullptr) sectionLabel(tr(item.section));
    else if (i > 0) gap(2);
    const bool home = std::string_view(item.path) == "/";
    const bool active = isPathActive(item.path, home);
    const std::string label = tr(item.labelKey);
    if (item.children.empty()) {
      if (navLink(item, label, active, -1, true).clicked) navigate(item.path);
      continue;
    }
    auto manual = g_manuallyToggled.find(item.path);
    const bool expanded = manual != g_manuallyToggled.end() ? manual->second : active;
    // An open section leaves the pill to the child that is current.
    const LinkResult r = navLink(item, label, active, expanded ? 1 : 0, !expanded);
    if (r.chevronClicked) {
      g_manuallyToggled[item.path] = !expanded;
      requestRedraw();
    } else if (r.clicked) {
      g_manuallyToggled[item.path] = true;
      navigate(item.children.front().path);
    }
    if (!expanded) continue;
    gap(1);
    for (size_t c = 0; c < item.children.size(); ++c) {
      const NavChild& child = item.children[c];
      if (c > 0) gap(1);
      const std::string key = std::string(item.path) + ">" + child.path;
      if (subLink(key.c_str(), tr(child.labelKey), isPathActive(child.path), tileColor(item.rgb))) navigate(child.path);
    }
    gap(3);
  }
  gap(4);
}

// Frosted glass: the blurred background with the interface's tone over it, a
// hairline and a soft light edge at the top.
void drawPanel(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  const Tokens& t = tokens();
  drawShadow(dl, min, max, kPanelRadius, t.glassShadowNear);
  const bool frosted = drawBlurredBackdrop(dl, min, max, kPanelRadius);
  // Without a blurred copy a sharp background would fight the text: near-solid.
  dl->AddRectFilled(min, max, frosted ? t.glassTintChrome : setAlpha(t.glassTintChrome, 0.94f), kPanelRadius);
  dl->AddRect(min, max, t.dark ? rgba(255, 255, 255, 0.10f) : rgba(0, 0, 0, 0.09f), kPanelRadius, 1.0f);
  drawInnerHighlight(dl, ImVec2(min.x + 1, min.y + 1), ImVec2(max.x - 1, max.y - 1), kPanelRadius - 1,
                     t.dark ? rgba(255, 255, 255, 0.14f) : rgba(255, 255, 255, 0.9f));
}

// A quiet square icon button (collapse, settings).
bool chromeButton(const char* id, IconId icon, ImVec2 pos, float size, bool active, NavAnim anim) {
  ImGui::SetCursorScreenPos(pos);
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
  markNoDrag();
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const ImGuiID iid = ImGui::GetItemID();
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float ht = tween(iid, hov || active ? 1.0f : 0.0f, 120, Ease::Ease);
  if (ht > 0) dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size), withAlpha(active ? t.fillPressed : t.fillHover, ht * 1.3f), kRowRadius);
  const float o = std::round((size - 16.0f) * 0.5f);
  drawNavIcon(dl, iid + 1, icon, ImVec2(pos.x + o, pos.y + o), 16.0f, detail::lerpColor(softInk(), t.textPrimary, ht), anim, hov);
  return clicked;
}

}  // namespace

void sidebar(float height) {
  const float panelH = std::max(0.0f, height);
  // The window is the whole column: the gap around the panel drags the app too.
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(ImVec2(kSidebarColumn, panelH));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##sidebar", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoNav);
  ImGui::PopStyleVar();
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 pmin(kSidebarInset, kSidebarInset), pmax(kSidebarInset + kSidebarWidth, panelH - kSidebarInset);
  drawPanel(dl, pmin, pmax);

  const float innerX = pmin.x + kPadX, innerW = kSidebarWidth - 2 * kPadX;
  // ---- Top: collapse, level with the traffic lights ----
  ImGui::PushID("##collapse");
  if (chromeButton("btn", IconId::Sidebar, ImVec2(innerX + innerW - 28.0f, kToolY), 28.0f, false, NavAnim::None)) {
    app().sidebarCollapsed = true;
    requestRedraw();
  }
  ImGui::PopID();
  tooltip(trc("nav.hideSidebar"));

  // ---- Brand: links home ----
  {
    const ImVec2 row(innerX + kLinkPadX, kBrandY);
    constexpr float logo = 24.0f;
    if (auto img = image(ImageId::Logo)) {
      const ImVec2 lmin(row.x, row.y + (kBrandH - logo) * 0.5f);
      drawImage(dl, *img, lmin, ImVec2(lmin.x + logo, lmin.y + logo), ImageFit::Cover, 7.0f);
    }
    float nameW = 0.0f;
    if (auto name = image(ImageId::LogoText)) {
      const float h = 16.0f, w = h * name->size().x / name->size().y;
      nameW = w;
      const ImVec2 nmin(row.x + logo + 9.0f, std::round(row.y + (kBrandH - h) * 0.5f));
      drawImage(dl, *name, nmin, ImVec2(nmin.x + w, nmin.y + h), ImageFit::Fill);
    }
    ImGui::SetCursorScreenPos(row);
    if (ImGui::InvisibleButton("##brand", ImVec2(logo + 9.0f + std::max(nameW, 60.0f), kBrandH))) navigate("/");
    markNoDrag();
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }

  // ---- Pages: take the free space and scroll internally ----
  const float listTop = kBrandY + kBrandH + 12.0f;
  const float footerTop = pmax.y - kPadBottom - kFooterH;
  const float listBottom = footerTop - 8.0f;
  ImGui::SetCursorScreenPos(ImVec2(innerX, listTop));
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

  // ---- Footer: the account and, beside it, Settings ----
  dl->AddLine(ImVec2(innerX + 4, footerTop - 4.5f), ImVec2(innerX + innerW - 4, footerTop - 4.5f), t.hairline);
  constexpr float gear = 32.0f;
  ImGui::SetCursorScreenPos(ImVec2(innerX, footerTop));
  userChip(innerW - gear - 4.0f);
  markNoDrag();
  if (chromeButton("/settings", IconId::Settings, ImVec2(innerX + innerW - gear, footerTop + (kFooterH - gear) * 0.5f), gear,
                   isPathActive("/settings"), NavAnim::Spin))
    navigate("/settings");
  tooltip(trc("nav.settings"));
  ImGui::End();
}

}  // namespace shiba::ui
