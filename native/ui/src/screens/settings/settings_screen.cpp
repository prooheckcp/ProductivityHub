// pages/Settings.tsx + Settings.css: the Settings page.
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>

#include "../../accounts/accounts.hpp"
#include "../../accounts/styled_controls.hpp"
#include "../../widgets/util.hpp"
#include "settings_parts.hpp"
#include "shiba/core/bundle.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/heartbeat_server.hpp"
#include "shiba/platform/login_item.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/services.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::settings {
namespace {

constexpr int kStatusPollMs = 4000;

struct FontEntry {
  FontChoice choice;
  const char* label;  // ThemeContext FONT_LABELS
};
constexpr FontEntry kFonts[] = {
    {FontChoice::System, "System default"}, {FontChoice::Serif, "Serif"},          {FontChoice::Rounded, "Rounded"},
    {FontChoice::Mono, "Monospace"},        {FontChoice::Comic, "Comic Sans"},     {FontChoice::Arial, "Arial"},
};

// CodeTrackerStatus as the page sees it (window.api.code.getStatus()).
struct CodeStatus {
  int port = 0;
  std::optional<std::string> currentFile;
  std::optional<TimeMs> lastHeartbeatAt;
};

struct PageState {
  int lastFrame = -10;
  std::optional<std::string> exportStatus;
  bool confirmingImport = false;
  bool importing = false;
  std::optional<CodeStatus> codeStatus;
  TimeMs nextPoll = 0;
  std::optional<TimeMs> lastSeenLive;  // the tracker's in-memory lastHeartbeatAt stand-in
  bool confirmingCodeReset = false;
  std::optional<std::string> codeResetStatus;
  float appearanceHeight = 0.0f;  // last frame's card height (mascot placement)
  float appearanceArtTop = 0.0f;  // last frame's end of the theme swatches, from the card's top
  bool debugApplied = false;
  std::string colorEdit;  // the open colour picker's working value
};
PageState g_page;

// ---- Code tracker status ----------------------------------------------------------

void pollCodeStatus(TimeMs now) {
  CodeStatus s;
  const Services& sv = services();
  if (sv.heartbeatPort) s.port = sv.heartbeatPort();
  else s.port = net::kDefaultCodeTrackerPort;  // screenshot mode: what the app would bind
  if (sv.liveCodingSession) {
    if (auto live = sv.liveCodingSession()) {
      s.currentFile = live->fileName;
      g_page.lastSeenLive = now;
    }
  }
  // The TS reads the tracker's own lastHeartbeatAt (in memory, reset at launch).
  // services() does not expose it, so the page remembers when it last saw a live
  // session; see the report for the proposed services().codeTrackerStatus hook.
  s.lastHeartbeatAt = g_page.lastSeenLive;
  g_page.codeStatus = s;
  g_page.nextPoll = now + kStatusPollMs;
}

// new Date(ms).toLocaleTimeString() (en-US style: 3:04:05 PM).
std::string localTimeString(TimeMs ms) {
  const std::time_t secs = static_cast<std::time_t>(ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &secs);
#else
  localtime_r(&secs, &tm);
#endif
  char buf[32];
  const int h12 = tm.tm_hour % 12 == 0 ? 12 : tm.tm_hour % 12;
  std::snprintf(buf, sizeof buf, "%d:%02d:%02d %s", h12, tm.tm_min, tm.tm_sec, tm.tm_hour < 12 ? "AM" : "PM");
  return buf;
}

// ---- Pieces -------------------------------------------------------------------------

// .settings__data-actions: flex row, gap 10.
bool actionButton(const std::string& label, const ButtonOptions& o, bool first) {
  if (!first) ImGui::SameLine(0, space::x2);
  return button(label, o);
}

// .settings__extension-button: the primary button (a link out).
constexpr const char* kExtensionLabel = "Get the extension##get-extension";
void extensionButton() {
  if (button(kExtensionLabel, ButtonOptions{ButtonVariant::Primary})) accounts::openUrl(core::kCodeTrackerMarketplaceUrl);
}

// The image painted as a grid mesh so the CSS mask (radial-gradient(120% 120% at
// 65% 55%, black 45%, transparent 92%)), the 0.9 opacity and the card's rounded
// clip (overflow: hidden) can be applied per vertex.
void drawMaskedMascot(ImDrawList* dl, const Texture& tex, ImVec2 imgMin, ImVec2 imgMax, ImVec2 cardMin, ImVec2 cardMax,
                      float cardRadius) {
  const float w = imgMax.x - imgMin.x, h = imgMax.y - imgMin.y;
  if (w <= 0 || h <= 0) return;
  // Only the visible part needs vertices.
  const float vx0 = std::max(imgMin.x, cardMin.x), vy0 = std::max(imgMin.y, cardMin.y);
  const float vx1 = std::min(imgMax.x, cardMax.x), vy1 = std::min(imgMax.y, cardMax.y);
  if (vx1 <= vx0 || vy1 <= vy0) return;
  constexpr float kCell = 3.0f;
  const int nx = std::max(1, static_cast<int>(std::ceil((vx1 - vx0) / kCell)));
  const int ny = std::max(1, static_cast<int>(std::ceil((vy1 - vy0) / kCell)));
  auto alphaAt = [&](float x, float y) {
    // Ellipse radii are 120% of the box; the stops are fractions of them.
    const float dx = (x - (imgMin.x + 0.65f * w)) / (1.2f * w);
    const float dy = (y - (imgMin.y + 0.55f * h)) / (1.2f * h);
    const float d = std::sqrt(dx * dx + dy * dy);
    float a = std::clamp(1.0f - (d - 0.45f) / (0.92f - 0.45f), 0.0f, 1.0f);
    // Rounded clip: signed distance to the card's rounded rectangle.
    const float r = cardRadius;
    const float qx = std::max(std::max(cardMin.x + r - x, x - (cardMax.x - r)), 0.0f);
    const float qy = std::max(std::max(cardMin.y + r - y, y - (cardMax.y - r)), 0.0f);
    const float sd = std::sqrt(qx * qx + qy * qy) - r;
    a *= std::clamp(0.5f - sd, 0.0f, 1.0f);
    return a * 0.9f;
  };
  dl->PushClipRect(cardMin, cardMax, true);
  dl->PushTexture(tex.ref());
  const int vtxCount = (nx + 1) * (ny + 1);
  const int idxCount = nx * ny * 6;
  dl->PrimReserve(idxCount, vtxCount);
  const ImDrawIdx base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
  for (int j = 0; j <= ny; ++j) {
    const float y = std::min(vy0 + j * kCell, vy1);
    for (int i = 0; i <= nx; ++i) {
      const float x = std::min(vx0 + i * kCell, vx1);
      const ImVec2 uv((x - imgMin.x) / w, (y - imgMin.y) / h);
      const int a = static_cast<int>(std::lround(alphaAt(x, y) * 255.0f));
      dl->PrimWriteVtx(ImVec2(x, y), uv, IM_COL32(255, 255, 255, a));
    }
  }
  for (int j = 0; j < ny; ++j) {
    for (int i = 0; i < nx; ++i) {
      const ImDrawIdx a = static_cast<ImDrawIdx>(base + j * (nx + 1) + i);
      const ImDrawIdx b = static_cast<ImDrawIdx>(a + 1);
      const ImDrawIdx c = static_cast<ImDrawIdx>(a + (nx + 1));
      const ImDrawIdx d = static_cast<ImDrawIdx>(c + 1);
      dl->PrimWriteIdx(a);
      dl->PrimWriteIdx(b);
      dl->PrimWriteIdx(d);
      dl->PrimWriteIdx(a);
      dl->PrimWriteIdx(d);
      dl->PrimWriteIdx(c);
    }
  }
  dl->PopTexture();
  dl->PopClipRect();
}

// ---- Cards ----------------------------------------------------------------------------

void languageCard() {
  beginCard("language");
  sectionTitle(IconId::Globe, 16.0f, tr("settings.language"));
  sectionDescription(tr("settings.languageDescription"));
  // "Match my system" is a real option: the empty value maps to null so the app
  // keeps following the OS.
  std::string systemName = "English";
  const std::string sys = detectSystemLanguage();
  for (const auto& l : languages())
    if (sys == l.code) systemName = l.nativeName;
  std::vector<accounts::SelectOption> options;
  options.push_back({"", tr("settings.languageSystem", {{"name", systemName}})});
  for (const auto& l : languages()) options.push_back({l.code, l.nativeName});
  std::string value = app().settings().language.value_or("");
  accounts::SelectStyle st;
  st.width = std::min(320.0f, ImGui::GetContentRegionAvail().x);  // min(20rem, 100%)
  if (accounts::nativeSelect("##language", &value, options, st))
    app().setLanguage(value.empty() ? std::nullopt : std::optional<std::string>(value));
  endCard();
  gap(space::x4);
}

void fontPicker() {
  const Tokens& t = tokens();
  const float availW = ImGui::GetContentRegionAvail().x;
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  float x = 0, y = 0, rowH = 0;
  // Pills like the chip recipe, control height: fillSubtle at rest, accentSoft +
  // accentText when selected, hairline outline.
  const float h = t.controlH;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  for (const auto& f : kFonts) {
    const bool active = app().settings().font == f.choice;
    TextStyle ls = t.type.button;
    ls.weight = active ? 600 : 550;
    const float w = std::round(textSize(f.label, t.type.button).x + 28 + 2);
    if (x > 0 && x + w > availW) {
      x = 0;
      y += rowH + space::x2;
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x + x, origin.y + y));
    ImGui::PushID(static_cast<int>(f.choice));
    const accounts::BoxState s = accounts::boxButton("##font", ImVec2(w, h));
    const ImGuiID id = ImGui::GetID("##font");
    ImGui::PopID();
    const detail::Interaction in = detail::interaction(id, s.hovered, s.held);
    const float selT = tween(detail::subId(id, "sel"), active ? 1.0f : 0.0f, 160, Ease::Ease);
    const ImVec2 min(origin.x + x, origin.y + y), max(min.x + w, min.y + h);
    const float r = t.radiusMd;
    dl->AddRectFilled(min, max, t.fillSubtle, r);
    if (in.hover > 0) dl->AddRectFilled(min, max, withAlpha(t.fillHover, in.hover), r);
    if (selT > 0) dl->AddRectFilled(min, max, withAlpha(t.accentSoftHover, selT), r);
    if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, in.press), r);
    dl->AddRect(min, max, detail::lerpColor(t.hairline, setAlpha(t.accentText, 0.35f), selT), r, 1.0f);
    ls.color = detail::lerpColor(detail::lerpColor(t.textSecondary, t.textPrimary, in.hover), detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f), selT);
    const float tw = textSize(f.label, ls).x;
    drawText(dl, ImVec2(std::round(min.x + (w - tw) * 0.5f), std::round(min.y + (h - lineBox(ls)) * 0.5f)), f.label, ls);
    if (s.clicked) app().setFont(f.choice);
    x += w + space::x2;
    rowH = std::max(rowH, h);
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(availW, y + rowH));
}

std::string toHexColor(const float c[3]) {
  char buf[8];
  auto b = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
  std::snprintf(buf, sizeof buf, "#%02x%02x%02x", b(c[0]), b(c[1]), b(c[2]));
  return buf;
}

void textColorPicker() {
  const Tokens& t = tokens();
  const auto& current = app().settings().textColor;
  const std::string shown = current.value_or("#17171a");
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  // <input type="color">: 36x36 sunken-glass well with the colour as an inner swatch.
  const accounts::BoxState s = accounts::boxButton("##text-color", ImVec2(36, 36));
  if (s.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const bool pickerOpen = ImGui::IsPopupOpen("##text-color-popup");
  const float hv = tween(ImGui::GetID("##text-color-hover"), s.hovered || pickerOpen ? 1.0f : 0.0f, 140, Ease::Ease);
  dl->AddRectFilled(p, ImVec2(p.x + 36, p.y + 36), t.inputBg, t.radiusMd);
  dl->AddRect(p, ImVec2(p.x + 36, p.y + 36), detail::lerpColor(t.inputBorder, t.inputBorderHover, hv), t.radiusMd, 1.0f);
  if (pickerOpen)
    dl->AddRect(ImVec2(p.x - 1.5f, p.y - 1.5f), ImVec2(p.x + 37.5f, p.y + 37.5f), t.focusRing, t.radiusMd + 1.5f, 3.0f);
  dl->AddRectFilled(ImVec2(p.x + 6, p.y + 6), ImVec2(p.x + 30, p.y + 30), hex(shown), t.radiusXs);
  dl->AddRect(ImVec2(p.x + 6, p.y + 6), ImVec2(p.x + 30, p.y + 30), t.border, t.radiusXs, 1.0f);
  if (s.clicked) {
    g_page.colorEdit = shown;
    ImGui::OpenPopup("##text-color-popup");
  }
  detail::PanelStyle ps;
  ps.width = 236;
  ps.padding = ImVec2(12, 12);
  ps.rounding = 8.0f;
  if (detail::beginPanelPopup("##text-color-popup", ImVec2(p.x, p.y + 40), ps)) {
    const ImU32 c = hex(g_page.colorEdit);
    float col[3] = {static_cast<float>((c >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f,
                    static_cast<float>((c >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f,
                    static_cast<float>((c >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(6, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, t.radiusXs);
    pushFont(t.type.caption.size, 500);
    ImGui::SetNextItemWidth(212);
    if (ImGui::ColorPicker3("##picker", col,
                            ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_DisplayHex |
                                ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_NoLabel)) {
      g_page.colorEdit = toHexColor(col);
      // onChange fires while dragging, as the browser's picker does.
      app().setTextColor(g_page.colorEdit);
    }
    popFont();
    ImGui::PopStyleVar(3);
    detail::endPanelPopup();
  }
  // .text-color-picker: align-items center, gap 10.
  TextStyle hint = t.type.secondary;
  hint.tabular = current.has_value();
  const std::string hintText = current ? *current : "Using theme default";
  drawText(dl, ImVec2(p.x + 36 + 10, std::round(p.y + (36 - lineBox(hint)) * 0.5f)), hintText, hint);
  if (current) {
    const ButtonOptions o{ButtonVariant::Ghost};
    const ImVec2 bs = buttonSize("Reset##text-color", o);
    const float bx = std::round(p.x + 36 + 10 + textSize(hintText, hint).x + 10);
    ImGui::SetCursorScreenPos(ImVec2(bx, std::round(p.y + (36 - bs.y) * 0.5f)));
    if (button("Reset##text-color", o)) app().setTextColor(std::nullopt);
  }
  ImGui::SetCursorScreenPos(p);
  ImGui::Dummy(ImVec2(36, 36));
}

void appearanceCard() {
  const Tokens& t = tokens();
  beginCard("appearance");
  ImDrawList* dl = ImGui::GetWindowDrawList();
  // The mascot sits under the content (z-index -1 in an isolated card): its own
  // channel below the content's.
  ImDrawListSplitter split;
  split.Split(dl, 2);
  split.SetCurrentChannel(dl, 0);
  {
    // .settings__appearance-art: right -14, bottom -60, width 190, behind the
    // content (z-index -1 inside the isolated card), clipped to the card.
    const ImVec2 inner = ImGui::GetCursorScreenPos();
    const CardOptions co;
    const ImVec2 cardMin(inner.x - co.padding.x, inner.y - co.padding.y);
    const float cardW = ImGui::GetContentRegionAvail().x + 2 * co.padding.x;
    if (g_page.appearanceHeight > 0) {
      if (auto tex = image(ImageId::ShibaArtist)) {
        const ImVec2 ts = tex->size();
        const float iw = 190.0f, ih = ts.x > 0 ? 190.0f * ts.y / ts.x : 190.0f;
        const ImVec2 cardMax(cardMin.x + cardW, cardMin.y + g_page.appearanceHeight);
        ImVec2 imgMax(cardMax.x + 14, cardMax.y + 60);
        ImVec2 imgMin(imgMax.x - iw, imgMax.y - ih);
        // The swatch grid above must stay readable (the last row's labels sat
        // under the art): slide the mascot down until it starts below the grid,
        // peeking up from the card's bottom edge instead.
        if (g_page.appearanceArtTop > 0) {
          const float minTop = cardMin.y + g_page.appearanceArtTop + space::x2;
          if (imgMin.y < minTop) {
            imgMax.y += minTop - imgMin.y;
            imgMin.y = minTop;
          }
        }
        drawMaskedMascot(dl, *tex, imgMin, imgMax, cardMin, cardMax, t.radiusLg);
      }
    }
  }
  split.SetCurrentChannel(dl, 1);
  const float top = ImGui::GetCursorScreenPos().y;
  sectionTitle(IconId::Palette, 16.0f, tr("settings.appearance"));
  sectionDescription(
      "Your theme sets the accent colour and a quiet glow behind the interface. The previews below show the full "
      "wallpaper, which you see when you hide the interface (the eye button on Home).");

  const std::vector<const Gradient*> colors = colorGradients(), effects = effectGradients();
  const std::string current = app().backgroundGradient().id;
  auto onChange = [](const std::string& id) { app().setBackgroundGradient(id); };
  gradientPicker("colors", "Background — static colors", current, colors, onChange);
  gradientPicker("effects", "Background — animated themes", current, effects, onChange);
  {
    const float artTop = ImGui::GetCursorScreenPos().y - (top - CardOptions{}.padding.y);
    if (std::abs(artTop - g_page.appearanceArtTop) > 0.5f) {
      g_page.appearanceArtTop = artTop;
      requestRedraw();
    }
  }

  sectionLabel("Font");
  fontPicker();
  sectionLabel("Text color");
  textColorPicker();
  const float bottom = ImGui::GetCursorScreenPos().y;
  split.Merge(dl);
  endCard();
  const float h = ImGui::GetItemRectSize().y;
  if (std::abs(h - g_page.appearanceHeight) > 0.5f) {
    g_page.appearanceHeight = h;
    requestRedraw();
  }
  (void)top;
  (void)bottom;
  gap(space::x4);
}

void persist(const AppSettings& s) {
  if (app().onSettingsChanged) app().onSettingsChanged(s);
}

// A development build (SHIBA_USER_DATA_DIR set) must never register itself at
// login: the app agent applies the same rule at startup.
bool mayTouchLoginItem() {
  const char* dir = std::getenv("SHIBA_USER_DATA_DIR");
  return (dir == nullptr || *dir == '\0') && !accounts::screenshotMode();
}

void startupCard() {
  beginCard("startup");
  sectionTitle(IconId::Play, 14.0f, tr("settings.startup"));
  sectionDescription(
      "When on, Shiba Track launches automatically when you log in and keeps tracking your app usage in the "
      "background — closing the window just hides it to the system tray/menu bar instead of quitting. Use the tray "
      "icon's \"Quit\" to actually exit.");
  const bool on = app().settings().launchAtLogin;
  if (toggleRow("##launch-at-login", "Launch at login", on)) {
    // ThemeContext.setLaunchAtLogin: save the setting, then apply it to the OS.
    AppSettings s = app().settings();
    s.launchAtLogin = !on;
    app().loadSettings(s);
    persist(s);
    if (mayTouchLoginItem()) platform::setLoginItemEnabled(s.launchAtLogin);
  }
  endCard();
  gap(space::x4);
}

void overlayCard() {
  beginCard("overlay");
  sectionTitle(IconId::Eye, 16.0f, tr("settings.overlay"));
  sectionDescription(
      "Shows a small, translucent card in the bottom-right corner of your screen for any running timer (from Time "
      "Tracker and from Alarms & Timers), so you can keep an eye on them — and pause them — while you're working in "
      "another app. It only appears when Shiba Track isn't the focused window, and stays click-through except over its "
      "buttons.");
  const bool on = app().settings().showTimerOverlay;
  if (toggleRow("##timer-overlay", "Show floating timer overlay", on)) {
    // The app subscribes to kSettingsChanged (published by the settings store) to
    // enable or tear down the overlay window.
    AppSettings s = app().settings();
    s.showTimerOverlay = !on;
    app().loadSettings(s);
    persist(s);
  }
  endCard();
  gap(space::x4);
}

void codeTrackerCard() {
  const Tokens& t = tokens();
  const TimeMs now = core::nowMs();
  if (now >= g_page.nextPoll) pollCodeStatus(now);
  requestRedrawIn(static_cast<int>(std::max<TimeMs>(50, g_page.nextPoll - now)));

  beginCard("code-tracker");
  sectionTitle(IconId::Code, 16.0f, tr("settings.codeTracker"));
  sectionDescription(
      "Install the Shiba Track VS Code extension to track how long you spend coding, per project, file, and language — "
      "see it under Stats → Code. It only counts time you're actively typing.");
  const auto& cs = g_page.codeStatus;
  const bool recentlyConnected =
      cs && cs->lastHeartbeatAt && now - *cs->lastHeartbeatAt < core::kCodeTrackerConnectedWindowMs;
  bool afterDescription = true;  // the next block's top margin collapses into 18px
  if (cs) {
    std::string label;
    if (!cs->lastHeartbeatAt)
      label = "Listening on port " + std::to_string(cs->port) + " — no connection from the extension yet";
    else if (recentlyConnected)
      label = "Connected — currently tracking " + cs->currentFile.value_or("idle");
    else
      label = "Listening on port " + std::to_string(cs->port) + " — last seen " + localTimeString(*cs->lastHeartbeatAt);
    toggleRow("##code-status", label, recentlyConnected, false);
    afterDescription = false;
  }
  if (!recentlyConnected) {
    // .settings__extension-prompt: margin-top 14, gap 14, align center.
    if (!afterDescription) gap(14);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const TextStyle& pt = t.type.secondary;
    const ImVec2 bsz = buttonSize(kExtensionLabel, ButtonOptions{ButtonVariant::Primary});
    const float textH = lineBox(pt) + space::x1_5 + bsz.y;
    const float h = std::max(36.0f, textH);
    if (auto icon = image(ImageId::VscodeExtensionIcon))
      drawImage(dl, *icon, ImVec2(p.x, p.y + (h - 36) * 0.5f), ImVec2(p.x + 36, p.y + (h - 36) * 0.5f + 36),
                ImageFit::Cover, t.radiusSm);
    const float tx = p.x + 36 + 14, ty = std::round(p.y + (h - textH) * 0.5f);
    drawText(dl, ImVec2(tx, ty), "Don't have it yet?", pt);
    ImGui::SetCursorScreenPos(ImVec2(tx, ty + lineBox(pt) + space::x1_5));
    extensionButton();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(36 + 14 + bsz.x, h));
    afterDescription = false;
  }
  if (!afterDescription) gap(14);
  if (actionButton("Reset code stats", ButtonOptions{ButtonVariant::Secondary}, true))
    g_page.confirmingCodeReset = true;
  if (g_page.codeResetStatus) statusLine(*g_page.codeResetStatus);
  endCard();
  gap(space::x4);
}

void dataCard() {
  beginCard("data");
  sectionTitle(IconId::Folder, 16.0f, tr("settings.data"));
  sectionDescription(
      "Export everything (timers, to-dos, stats, achievements, settings) to a JSON file you can move to another "
      "computer. Importing replaces all local data with the file's contents.");
  if (actionButton("Export data", ButtonOptions{ButtonVariant::Secondary}, true)) {
    accounts::showSaveFileDialog({{"JSON", "json"}}, core::defaultExportFileName(core::nowMs()),
                                 [](std::optional<std::string> path) {
                                   if (!path) {
                                     g_page.exportStatus.reset();
                                     return;
                                   }
                                   auto db = app().db();
                                   std::string err;
                                   if (db && core::exportDataToFile(*db, *path, &err))
                                     g_page.exportStatus = "Exported to " + *path;
                                   else
                                     g_page.exportStatus = "Export failed: " + (err.empty() ? std::string("no data") : err);
                                   requestRedraw();
                                 });
  }
  ButtonOptions io{ButtonVariant::Secondary};
  io.disabled = g_page.importing;
  if (actionButton(g_page.importing ? "Importing…##import" : "Import data##import", io, false))
    g_page.confirmingImport = true;
  if (g_page.exportStatus) statusLine(*g_page.exportStatus);
  endCard();
  gap(space::x4);
}

void handleImportConfirmed() {
  g_page.importing = true;
  accounts::showOpenFileDialog({{"JSON", "json"}}, [](std::optional<std::string> path) {
    if (!path) {
      g_page.importing = false;
      requestRedraw();
      return;
    }
    auto db = app().db();
    std::string err;
    const bool ok = db && core::importDataFromFile(*db, *path, &err);
    g_page.importing = false;
    // window.location.reload(): the stores publish their change topics on write,
    // so the other screens refresh; the UI's own copies are reloaded here.
    if (ok) {
      accounts::reloadSettingsFromStore();
      g_page.exportStatus.reset();
    } else {
      g_page.exportStatus = "Import failed: " + (err.empty() ? std::string("unreadable file") : err);
    }
    requestRedraw();
  });
}

void handleCodeResetConfirmed() {
  // window.api.code.resetStats(): resetCodingSessions + resetCodingProgress (+ the
  // tracker's in-memory session; see the report for the proposed engine hook).
  if (auto db = app().db()) {
    core::resetCodingSessions(*db);
    core::resetCodingProgress(*db);
  }
  g_page.lastSeenLive.reset();
  g_page.nextPoll = 0;
  g_page.codeResetStatus = "Code stats cleared";
  requestRedraw();
}

void applyDebugState() {
  if (g_page.debugApplied) return;
  g_page.debugApplied = true;
  if (accounts::debugStateIs("settings.confirm-import")) g_page.confirmingImport = true;
  if (accounts::debugStateIs("settings.confirm-code-reset")) g_page.confirmingCodeReset = true;
}

void drawSettings(const Route&) {
  // Remount (the route was left and came back): reset the page's local state as
  // React would.
  const int frame = ImGui::GetFrameCount();
  if (frame - g_page.lastFrame > 1) {
    const float keepHeight = g_page.appearanceHeight;
    const auto lastSeen = g_page.lastSeenLive;
    g_page = PageState{};
    g_page.appearanceHeight = keepHeight;
    g_page.lastSeenLive = lastSeen;
    wakaTimeCardUnmounted();
  }
  g_page.lastFrame = frame;
  applyDebugState();
  // Screenshot checks of the lower sections: SHIBA_DEBUG_STATE=settings.scroll.<px>.
  if (accounts::screenshotMode() && accounts::debugStateIs("settings.scroll")) {
    const std::string& d = accounts::debugState();
    ImGui::SetScrollY(std::strtof(d.c_str() + std::string("settings.scroll.").size(), nullptr));
  }

  // The theme picker's lock state needs the unlocked achievements.
  if (!app().achievementsLoaded) {
    if (auto db = app().db()) {
      const auto progress = core::getAchievementProgress(*db);
      std::set<std::string> ids;
      for (const auto& [id, at] : progress.unlocked) ids.insert(id);
      app().setUnlockedAchievements(std::move(ids));
    }
  }

  pageHeader(tr("settings.title"), "Personalize the look of your workspace.");
  accountSettingsCard();
  languageCard();
  appearanceCard();
  startupCard();
  overlayCard();
  codeTrackerCard();
  wakaTimeImportCard();
  dataCard();

  if (g_page.confirmingCodeReset) {
    const ConfirmResult r = confirmDialog(
        "Reset code stats?",
        "This clears all recorded coding time, per-language/project/file breakdowns, and coding achievement progress. "
        "This can't be undone.",
        &g_page.confirmingCodeReset, "Reset", true);
    if (r == ConfirmResult::Confirmed) handleCodeResetConfirmed();
  }
  if (g_page.confirmingImport) {
    const ConfirmResult r = confirmDialog(
        "Import data?",
        "This overwrites all timers, to-dos, stats, and achievements currently on this computer with the contents of "
        "the file you pick. This can't be undone.",
        &g_page.confirmingImport, "Choose file & import", true);
    if (r == ConfirmResult::Confirmed) handleImportConfirmed();
  }
}

}  // namespace
}  // namespace shiba::ui::settings

SHIBA_SCREEN("settings", shiba::ui::settings::drawSettings);
