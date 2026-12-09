// onboarding/WelcomeScreen.tsx + WelcomeScreen.css. Shown once, right after an
// account is created, to collect language, username, picture and country (and
// a theme + font). Language comes first: every later step is then shown in the
// language the user just picked.
#include <SDL3/SDL.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>

#include "../accounts/accounts.hpp"
#include "../accounts/styled_controls.hpp"
#include "../widgets/util.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/net/http.hpp"
#include "shiba/net/profile.hpp"
#include "shiba/ui/backgrounds.hpp"
#include "shiba/ui/widgets.hpp"
#include "shiba/ui/services.hpp"

namespace shiba::ui::accounts {
namespace {

enum Step { kLanguage, kUsername, kAvatar, kCountry, kCustomize, kStepCount };
const char* kStepNames[] = {"language", "username", "avatar", "country", "customize"};

const FontChoice kFontChoices[] = {FontChoice::System, FontChoice::Serif, FontChoice::Rounded,
                                   FontChoice::Mono,   FontChoice::Comic, FontChoice::Arial};
const char* fontLabel(FontChoice f) {
  switch (f) {
    case FontChoice::System: return "System default";
    case FontChoice::Serif: return "Serif";
    case FontChoice::Rounded: return "Rounded";
    case FontChoice::Mono: return "Monospace";
    case FontChoice::Comic: return "Comic Sans";
    case FontChoice::Arial: return "Arial";
  }
  return "";
}

struct WelcomeState {
  bool init = false;
  int step = 0;
  bool forward = true;
  double stepShownAt = -10.0;
  double cardShownAt = -10.0;
  std::string username;
  int avatarIndex = 0;
  std::optional<std::string> avatarFileBytes;  // held, not uploaded, until Finish
  std::string avatarContentType;
  std::shared_ptr<Texture> avatarPreview;
  std::optional<std::string> country;
  bool countryDetected = false;
  bool countryLookupStarted = false;
  std::optional<std::string> error;
  bool saving = false;
  float lastCardH = 600.0f;
  uint64_t generation = 0;
};
WelcomeState g_w;

std::mt19937& rng() {
  static std::mt19937 r{std::random_device{}()};
  return r;
}

void initState() {
  if (g_w.init) return;
  g_w.init = true;
  g_w.username = core::randomUsername();
  g_w.avatarIndex = static_cast<int>(rng()() % 6);
  g_w.cardShownAt = ImGui::GetTime();
  g_w.stepShownAt = ImGui::GetTime();
  const std::string& d = debugState();
  for (int i = 0; i < kStepCount; ++i)
    if (d == std::string("auth.onboarding.") + kStepNames[i]) g_w.step = i;
  if (screenshotMode()) {
    g_w.username = "SwiftShiba4821";
    g_w.avatarIndex = 2;
    g_w.country = "JP";
    g_w.countryDetected = true;
    g_w.cardShownAt = g_w.stepShownAt = -10.0;
  }
}

// Pre-fill the country from IP -> OS locale, as an editable default.
void startCountryLookup() {
  if (g_w.countryLookupStarted || screenshotMode()) return;
  g_w.countryLookupStarted = true;
  net::HttpClient* http = services().http;
  const uint64_t gen = g_w.generation;
  runAsync([http, gen] {
    std::optional<std::string> detected;
    if (http) detected = net::fetchCountryByIp(*http);
    if (!detected) {
      int count = 0;
      SDL_Locale** locales = SDL_GetPreferredLocales(&count);
      if (locales && count > 0 && locales[0]) {
        std::string tag = locales[0]->language ? locales[0]->language : "";
        if (locales[0]->country) tag += std::string("-") + locales[0]->country;
        detected = core::countryFromLocaleTag(tag);
      }
      if (locales) SDL_free(locales);
    }
    core::MainQueue::instance().post([detected, gen] {
      if (gen != g_w.generation || !detected) return;
      if (!g_w.country) g_w.country = detected;
      g_w.countryDetected = true;
      requestRedraw();
    });
  });
}

void goTo(int step, bool forward) {
  g_w.forward = forward;
  g_w.step = std::clamp(step, 0, kStepCount - 1);
  g_w.stepShownAt = ImGui::GetTime();
  requestRedraw();
}

void goNext() {
  g_w.error.reset();
  if (g_w.step == kUsername && trim(g_w.username).empty()) {
    g_w.error = tr("welcome.usernameEmpty");
    return;
  }
  goTo(g_w.step + 1, true);
}

void goBack() {
  g_w.error.reset();
  goTo(g_w.step - 1, false);
}

void handleFinishResult(const std::optional<std::string>& err) {
  g_w.saving = false;
  if (!err) return;
  if (*err == "taken") {
    g_w.error = tr("welcome.usernameTaken");
    goTo(kUsername, false);
  } else if (*err == "empty") {
    g_w.error = tr("welcome.usernameEmpty");
    goTo(kUsername, false);
  } else {
    g_w.error = *err;
  }
  requestRedraw();
}

void finish() {
  g_w.saving = true;
  g_w.error.reset();
  const std::string username = trim(g_w.username);
  const std::optional<std::string> country = g_w.country;
  if (g_w.avatarFileBytes) {
    // A real picture goes to storage first so the row holds a URL.
    uploadAvatar(*g_w.avatarFileBytes, g_w.avatarContentType,
                 [username, country](const std::optional<std::string>& err, const std::optional<std::string>& url) {
                   if (err) {
                     g_w.saving = false;
                     g_w.error = *err;
                     requestRedraw();
                     return;
                   }
                   completeOnboarding(username, url, country, handleFinishResult);
                 });
    return;
  }
  completeOnboarding(username, templateToken(g_w.avatarIndex), country, handleFinishResult);
}

void pickAvatarFile() {
  showOpenFileDialog({{"Images", "png;jpg;jpeg;gif;webp;bmp"}}, [](std::optional<std::string> path) {
    if (!path) return;
    std::ifstream in(*path, std::ios::binary);
    if (!in) return;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string bytes = ss.str();
    auto tex = Texture::fromMemory(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size());
    if (!tex) return;
    std::string ext = path->substr(path->find_last_of('.') + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    g_w.avatarContentType = ext == "png" ? "image/png" : ext == "gif" ? "image/gif" : ext == "webp" ? "image/webp"
                                       : ext == "bmp" ? "image/bmp" : "image/jpeg";
    g_w.avatarFileBytes = std::move(bytes);
    g_w.avatarPreview = tex;
    requestRedraw();
  });
}

// ---- Drawing helpers ----

float centeredX(float innerLeft, float innerW, float w) { return innerLeft + (innerW - w) * 0.5f; }

// .welcome__btn: the kit's button (primary = accent with sheen, secondary =
// glass); the call to action keeps its min-width of 8.5rem.
ButtonOptions flowButtonOptions(bool primary, bool disabled) {
  ButtonOptions o;
  o.variant = primary ? ButtonVariant::Primary : ButtonVariant::Secondary;
  o.disabled = disabled;
  return o;
}

float flowButtonWidth(const std::string& label, bool primary) {
  const float w = buttonSize(label, flowButtonOptions(primary, false)).x;
  return primary ? std::max(w, 136.0f) : w;
}

bool flowButton(const char* id, const std::string& label, bool primary, bool disabled, float x) {
  ButtonOptions o = flowButtonOptions(primary, disabled);
  o.width = flowButtonWidth(label, primary);
  ImGui::SetCursorScreenPos(ImVec2(std::round(x), ImGui::GetCursorScreenPos().y));
  return button(label + id, o);
}

void centeredText(const std::string& s, const TextStyle& base, float innerW, float maxW = 0) {
  TextStyle st = base;
  st.wrap = true;
  st.align = 0.5f;
  if (maxW > 0 && maxW < innerW) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p.x + (innerW - maxW) * 0.5f, p.y));
    st.wrapWidth = maxW;
    ImGui::PushTextWrapPos(p.x + (innerW - maxW) * 0.5f + maxW);
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    const float saved = win->ContentRegionRect.Max.x, savedW = win->WorkRect.Max.x;
    win->ContentRegionRect.Max.x = win->WorkRect.Max.x = p.x + (innerW - maxW) * 0.5f + maxW;
    text(s, st);
    win->ContentRegionRect.Max.x = saved;
    win->WorkRect.Max.x = savedW;
    ImGui::PopTextWrapPos();
    ImGui::SetCursorScreenPos(ImVec2(p.x, ImGui::GetCursorScreenPos().y));
  } else {
    text(s, st);
  }
}

void drawStepBody(float left, float innerW) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  TextStyle titleSt = t.type.stat;  // step titles: the stat size, proportional figures
  titleSt.tabular = false;
  titleSt.lineHeight = 1.35f;
  TextStyle helpSt = t.type.secondary;
  helpSt.lineHeight = 1.5f;
  const float helpMax = 255.0f;  // max-width: 34ch
  constexpr float kGapBody = 8.0f;

  switch (g_w.step) {
    case kLanguage: {
      centeredText(tr("welcome.languageStep"), titleSt, innerW);
      gap(kGapBody);
      centeredText(tr("welcome.languageHelp"), helpSt, innerW, helpMax);
      gap(kGapBody + 8);  // margin-top .5rem
      // grid: repeat(auto-fit, minmax(9rem, 1fr)), gap .5rem
      const int cols = std::max(1, static_cast<int>((innerW + 8) / (144 + 8)));
      const float cw = (innerW - 8 * (cols - 1)) / cols;
      const float ch = t.controlH + 8.0f;
      const auto& langs = languages();
      const ImVec2 origin = ImGui::GetCursorScreenPos();
      for (size_t i = 0; i < langs.size(); ++i) {
        const int col = static_cast<int>(i) % cols, row = static_cast<int>(i) / cols;
        const ImVec2 p(origin.x + col * (cw + 8), origin.y + row * (ch + 8));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(static_cast<int>(i));
        BoxState s = boxButton("##lang", ImVec2(cw, ch));
        const ImGuiID hid = ImGui::GetID("##lang");
        ImGui::PopID();
        const bool active = app().language() == langs[i].code;
        const detail::Interaction in = detail::interaction(hid, s.hovered, s.held);
        const float selT = tween(detail::subId(hid, "sel"), active ? 1.0f : 0.0f, 160, Ease::Ease);
        const ImVec2 min(std::round(p.x), std::round(p.y)), max(std::round(p.x + cw), std::round(p.y + ch));
        const float r = t.radiusMd;
        // Option card: fillSubtle at rest, hover pill, accentSoft + accent ring when chosen.
        dl->AddRectFilled(min, max, t.fillSubtle, r);
        if (in.hover > 0) dl->AddRectFilled(min, max, withAlpha(t.fillHover, in.hover), r);
        if (selT > 0) dl->AddRectFilled(min, max, withAlpha(t.accentSoft, selT), r);
        if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, in.press), r);
        if (selT > 0)
          dl->AddRect(ImVec2(min.x - 1.5f, min.y - 1.5f), ImVec2(max.x + 1.5f, max.y + 1.5f), withAlpha(t.focusRing, selT), r + 1.5f, 3.0f);
        dl->AddRect(min, max, detail::lerpColor(t.hairline, setAlpha(t.accentText, 0.75f), selT), r, 1.0f + 0.5f * selT);
        // (The flag emoji needs a colour-emoji font; the native name stands alone.)
        TextStyle ns = t.type.subheading;
        ns.color = detail::lerpColor(t.textPrimary, detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f), selT);
        drawText(dl, ImVec2(min.x + 14.0f, std::round(min.y + (ch - lineBox(ns)) * 0.5f)), langs[i].nativeName, ns);
        if (active) drawIcon(dl, IconId::Check, ImVec2(max.x - 12.0f - 14.0f, std::round(min.y + (ch - 14.0f) * 0.5f)), 14.0f, detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f));
        if (s.clicked) app().setLanguage(std::string(langs[i].code));
      }
      const int rows = (static_cast<int>(langs.size()) + cols - 1) / cols;
      ImGui::SetCursorScreenPos(origin);
      ImGui::Dummy(ImVec2(innerW, rows * ch + (rows - 1) * 8));
      break;
    }
    case kUsername: {
      centeredText(tr("welcome.usernameStep"), titleSt, innerW);
      gap(kGapBody);
      centeredText(tr("welcome.usernameHelp"), helpSt, innerW, helpMax);
      gap(kGapBody + 8);
      const std::string shuffle = tr("welcome.usernameShuffle");
      const float bw = buttonSize(shuffle).x;
      InputStyle st;
      st.placeholder = trc("welcome.usernamePlaceholder");
      st.fontSize = t.type.body.size;
      st.padding = ImVec2(12.0f, std::floor((t.controlH - 2 - st.fontSize * st.lineHeight) * 0.5f));
      st.radius = t.radiusMd;
      st.maxLength = 32;
      st.autoFocus = true;
      st.width = innerW - bw - 8;
      const ImVec2 p = ImGui::GetCursorScreenPos();
      bool enter = false;
      styledInput("##welcome-username", &g_w.username, st, &enter);
      if (enter) goNext();
      const float ih = styledInputHeight(st);
      const float bh = buttonSize(shuffle).y;
      ImGui::SetCursorScreenPos(ImVec2(p.x + innerW - bw, std::round(p.y + (ih - bh) * 0.5f)));
      if (button(shuffle + "##shuffle")) g_w.username = core::randomUsername();
      ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + ih));
      ImGui::Dummy(ImVec2(innerW, 0));
      break;
    }
    case kAvatar: {
      centeredText(tr("welcome.avatarStep"), titleSt, innerW);
      gap(kGapBody);
      centeredText(tr("welcome.avatarHelp"), helpSt, innerW, helpMax);
      gap(kGapBody + 4);
      {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 min(centeredX(left, innerW, 84), p.y), max(min.x + 84, p.y + 84);
        auto tex = g_w.avatarPreview ? g_w.avatarPreview : avatarTemplate(g_w.avatarIndex);
        if (tex) drawImage(dl, *tex, min, max, ImageFit::Cover, 42.0f);
        dl->AddCircle(ImVec2(min.x + 42, min.y + 42), 44.5f, t.focusRing, 64, 3.0f);
        dl->AddCircle(ImVec2(min.x + 42, min.y + 42), 42.0f, setAlpha(t.accentText, 0.9f), 64, 2.0f);
        ImGui::Dummy(ImVec2(innerW, 84));
      }
      gap(4 + kGapBody + 4);
      {
        const float total = 6 * 48 + 5 * 8;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float x0 = centeredX(left, innerW, total);
        for (int i = 0; i < 6; ++i) {
          const ImVec2 bp(x0 + i * 56, p.y);
          ImGui::SetCursorScreenPos(bp);
          ImGui::PushID(i);
          BoxState s = boxButton("##av", ImVec2(48, 48));
          const float lift = tween(ImGui::GetID("##av"), s.hovered ? -2.0f : 0.0f, 150, Ease::Ease);
          ImGui::PopID();
          const ImVec2 min(bp.x, bp.y + lift), max(bp.x + 48, bp.y + 48 + lift);
          if (auto tex = avatarTemplate(i)) drawImage(dl, *tex, min, max, ImageFit::Cover, 24.0f);
          if (!g_w.avatarPreview && i == g_w.avatarIndex) {
            dl->AddCircle(ImVec2(min.x + 24, min.y + 24), 26.5f, t.focusRing, 48, 3.0f);
            dl->AddCircle(ImVec2(min.x + 24, min.y + 24), 24.0f, setAlpha(t.accentText, 0.9f), 48, 2.0f);
          } else {
            dl->AddCircle(ImVec2(min.x + 24, min.y + 24), 24.0f, t.hairline, 48, 1.0f);
          }
          if (s.clicked) {
            g_w.avatarIndex = i;
            g_w.avatarFileBytes.reset();
            g_w.avatarPreview.reset();
          }
        }
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(innerW, 48));
      }
      gap(8 + kGapBody + 4);
      {
        const std::string label = tr("welcome.avatarUpload");
        ButtonOptions bo;
        bo.icon = IconId::Image;
        bo.iconSize = 16.0f;
        const float bw = buttonSize(label, bo).x;
        ImGui::SetCursorScreenPos(ImVec2(centeredX(left, innerW, bw), ImGui::GetCursorScreenPos().y));
        if (button(label + "##upload", bo)) pickAvatarFile();
      }
      break;
    }
    case kCountry: {
      centeredText(tr("welcome.countryStep"), titleSt, innerW);
      gap(kGapBody);
      centeredText(tr("welcome.countryHelp"), helpSt, innerW, helpMax);
      gap(kGapBody + 9.6f);
      std::vector<SelectOption> opts;
      opts.push_back({"", tr("welcome.countryNone")});
      std::vector<core::Country> sorted = core::countries();
      std::sort(sorted.begin(), sorted.end(), [](const core::Country& a, const core::Country& b) {
        return std::string(a.name) < std::string(b.name);
      });
      for (const auto& c : sorted) opts.push_back({c.code, c.name});
      std::string value = g_w.country.value_or("");
      SelectStyle ss;
      ss.width = std::min(272.0f, innerW);
      ss.fontSize = t.type.body.size;
      ss.padding = ImVec2(12.0f, (t.controlH - 2 - ss.fontSize * 1.2f) * 0.5f);
      ss.radius = t.radiusMd;
      ImGui::SetCursorScreenPos(ImVec2(centeredX(left, innerW, ss.width), ImGui::GetCursorScreenPos().y));
      if (nativeSelect("##welcome-country", &value, opts, ss)) g_w.country = value.empty() ? std::nullopt : std::optional(value);
      if (g_w.countryDetected && g_w.country) {
        gap(kGapBody);
        ImGui::SetCursorScreenPos(ImVec2(left, ImGui::GetCursorScreenPos().y));
        centeredText(tr("welcome.countryDetected"), helpSt, innerW, helpMax);
      }
      break;
    }
    case kCustomize: {
      centeredText(tr("welcome.customizeStep"), titleSt, innerW);
      gap(kGapBody);
      centeredText(tr("welcome.customizeHelp"), helpSt, innerW, helpMax);
      auto fieldLabel = [&](const std::string& s) {
        gap(kGapBody + 12);
        // Small-caps label (type.label: uppercase, tracked, tertiary).
        TextStyle ls = t.type.label;
        ls.lineHeight = 1.5f;
        const float lw = textSize(s, ls).x;
        drawText(dl, ImVec2(std::round(centeredX(left, innerW, lw)), ImGui::GetCursorScreenPos().y), s, ls);
        ImGui::Dummy(ImVec2(innerW, lineBox(ls)));
      };
      fieldLabel(tr("welcome.customizeTheme"));
      gap(kGapBody);
      {
        // Only the static themes: a picker full of locked swatches is a worse
        // first impression. Picking one applies it at once (live preview).
        const auto themes = colorGradients();
        const int perRow = std::max(1, static_cast<int>((innerW + 8) / 52));
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const int n = static_cast<int>(themes.size());
        const int rows = (n + perRow - 1) / perRow;
        for (int i = 0; i < n; ++i) {
          const int row = i / perRow, col = i % perRow;
          const int inRow = std::min(perRow, n - row * perRow);
          const float rowW = inRow * 44 + (inRow - 1) * 8;
          const ImVec2 p(centeredX(left, innerW, rowW) + col * 52, origin.y + row * 52);
          ImGui::SetCursorScreenPos(p);
          ImGui::PushID(i);
          BoxState s = boxButton("##theme", ImVec2(44, 44));
          const ImGuiID hid = ImGui::GetID("##theme");
          ImGui::PopID();
          const Gradient& g = *themes[i];
          const bool active = g.id == app().settings().backgroundGradient;
          const float lift = tween(hid, s.hovered ? -2.0f : 0.0f, 160, Ease::Spring);
          const float hoverT = tween(hid + 1, s.hovered ? 1.0f : 0.0f, 160, Ease::Ease);
          const ImVec2 min(p.x, p.y + lift), max(p.x + 44, p.y + 44 + lift);
          // Swatch: the theme's gradient clipped to a rounded box, hairline edge,
          // selected = accent ring + focus ring (no solid mask, so it sits on glass).
          const float r = t.radiusMd;
          drawGlassShadow(dl, min, max, r, 0.7f + 0.3f * hoverT, hoverT);
          const ClipMark mark = clipMark(dl);
          drawThemeSwatch(dl, min, max, g);
          clipToRoundedRect(dl, mark, min, max, r);
          drawInnerHighlight(dl, min, max, r, t.glassHighlight);
          dl->AddRect(min, max, active ? setAlpha(t.accentText, 0.9f) : t.border, r, active ? 2.0f : 1.0f);
          if (active) {
            dl->AddRect(ImVec2(min.x - 1.5f, min.y - 1.5f), ImVec2(max.x + 1.5f, max.y + 1.5f), t.focusRing, r + 1.5f, 3.0f);
            drawIcon(dl, IconId::Check, ImVec2(min.x + 15, min.y + 15), 14.0f, luminance(g.contrast) > 0.45f ? g.contrast : t.textPrimary);
          }
          if (s.hovered) tooltip(g.name.c_str());
          if (s.clicked) app().setBackgroundGradient(g.id);
        }
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(ImVec2(innerW, rows * 44 + (rows - 1) * 8));
      }
      fieldLabel(tr("welcome.customizeFont"));
      gap(kGapBody);
      {
        TextStyle fontSt = t.type.button;
        std::vector<float> widths;
        for (FontChoice f : kFontChoices) widths.push_back(std::round(textSize(fontLabel(f), fontSt).x + 2 * 12.8f + 2));
        const float h = t.controlHSm + 4.0f;
        // flex-wrap with centring: lay out rows greedily.
        std::vector<std::vector<int>> rows(1);
        float rowW = 0;
        for (int i = 0; i < 6; ++i) {
          const float add = (rows.back().empty() ? 0 : 6.4f) + widths[i];
          if (rowW + add > innerW && !rows.back().empty()) {
            rows.push_back({});
            rowW = 0;
          }
          rowW += rows.back().empty() ? widths[i] : add;
          rows.back().push_back(i);
        }
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        float y = origin.y;
        for (const auto& row : rows) {
          float w = 0;
          for (size_t k = 0; k < row.size(); ++k) w += widths[row[k]] + (k ? 6.4f : 0);
          float x = std::round(centeredX(left, innerW, w));
          for (int i : row) {
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::PushID(i);
            BoxState s = boxButton("##font", ImVec2(widths[i], h));
            ImGui::PopID();
            const bool active = app().settings().font == kFontChoices[i];
            const ImGuiID fid = ImGui::GetID(i + 9300);
            const detail::Interaction in = detail::interaction(fid, s.hovered, s.held);
            const float selT = tween(detail::subId(fid, "sel"), active ? 1.0f : 0.0f, 160, Ease::Ease);
            const ImVec2 min(x, y), max(x + widths[i], y + h);
            const float r = h * 0.5f;
            dl->AddRectFilled(min, max, t.fillSubtle, r);
            if (in.hover > 0) dl->AddRectFilled(min, max, withAlpha(t.fillHover, in.hover), r);
            if (selT > 0) dl->AddRectFilled(min, max, withAlpha(t.accentSoftHover, selT), r);
            if (in.press > 0) dl->AddRectFilled(min, max, withAlpha(t.fillPressed, in.press), r);
            dl->AddRect(min, max, detail::lerpColor(t.hairline, setAlpha(t.accentText, 0.35f), selT), r, 1.0f);
            TextStyle fs2 = fontSt;
            fs2.color = detail::lerpColor(detail::lerpColor(t.textSecondary, t.textPrimary, in.hover), detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f), selT);
            drawText(dl, ImVec2(std::round(x + 1 + 12.8f), std::round(y + (h - lineBox(fs2)) * 0.5f)), fontLabel(kFontChoices[i]), fs2);
            if (s.clicked) app().setFont(kFontChoices[i]);
            x += widths[i] + 6.4f;
          }
          y += h + 6.4f;
        }
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(ImVec2(innerW, y - 6.4f - origin.y));
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace

void resetWelcomeScreen() {
  const uint64_t gen = g_w.generation + 1;
  g_w = WelcomeState{};
  g_w.generation = gen;
}

void drawWelcomeScreen() {
  initState();
  startCountryLookup();
  const Tokens& t = tokens();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImVec2 vmin = vp->Pos, vmax(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
  // Through the glass system, so the card below has a blurred backdrop to sample.
  drawBackdrop(ImGui::GetBackgroundDrawList(), vmin, vmax);

  ImGui::SetNextWindowPos(vmin);
  ImGui::SetNextWindowSize(vp->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##welcome", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImGui::PopStyleVar();
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // welcome-card-in: 420ms, translateY(14px) scale(.985) -> none.
  const float cardT = std::clamp(static_cast<float>((ImGui::GetTime() - g_w.cardShownAt) * 1000.0 / 420.0), 0.0f, 1.0f);
  const float stepT = std::clamp(static_cast<float>((ImGui::GetTime() - g_w.stepShownAt) * 1000.0 / 340.0), 0.0f, 1.0f);
  if (cardT < 1.0f || stepT < 1.0f) requestRedraw();
  const float cardE = ease(Ease::Spring, cardT);

  const float cardW = std::min(560.0f, vp->Size.x - 40.0f);
  const float innerW = cardW - 64 - 2;
  const float scrollY = ImGui::GetScrollY();
  const float cardX = std::round(vmin.x + (vp->Size.x - cardW) * 0.5f);
  const float cardY = std::round(vmin.y + std::max(32.0f, (vp->Size.y - g_w.lastCardH) * 0.5f) - scrollY + 14.0f * (1 - cardE));
  const float left = cardX + 1 + 32;

  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardE);
  ImDrawListSplitter split;
  split.Split(dl, 2);
  split.SetCurrentChannel(dl, 1);
  ImGui::SetCursorScreenPos(ImVec2(left, cardY + 1 + 32));
  ImGui::BeginGroup();
  ImGuiWindow* win = ImGui::GetCurrentWindow();
  const float savedMax = win->ContentRegionRect.Max.x, savedWork = win->WorkRect.Max.x;
  win->ContentRegionRect.Max.x = win->WorkRect.Max.x = left + innerW;

  // ---- header ----
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (auto logo = image(ImageId::Logo))
      drawImage(dl, *logo, ImVec2(centeredX(left, innerW, 64), p.y), ImVec2(centeredX(left, innerW, 64) + 64, p.y + 64),
                ImageFit::Contain);
    ImGui::Dummy(ImVec2(innerW, 64));
    gap(8);
    TextStyle ts = t.type.title;
    ts.lineHeight = 1.35f;
    centeredText(tr("welcome.title"), ts, innerW);
    gap(space::x1_5);
    TextStyle ss = t.type.body;
    ss.color = t.textSecondary;
    centeredText(tr("welcome.subtitle"), ss, innerW);
    gap(space::x2);
  }
  constexpr float kCardGap = 5.6f;
  // ---- progress pips ----
  gap(kCardGap + 12);
  {
    const float pipW = 36.0f, pipH = 6.0f, pg = space::x1_5;
    const float total = kStepCount * pipW + (kStepCount - 1) * pg;
    const ImVec2 p(ImGui::GetCursorScreenPos().x, std::round(ImGui::GetCursorScreenPos().y));
    const float x0 = std::round(centeredX(left, innerW, total));
    for (int i = 0; i < kStepCount; ++i) {
      const ImVec2 min(x0 + i * (pipW + pg), p.y), max(min.x + pipW, p.y + pipH);
      dl->AddRectFilled(min, max, t.fillPressed, pipH * 0.5f);
      const ImGuiID id = ImGui::GetID(i + 9100);
      const float fill = tween(id, i <= g_w.step ? 1.0f : 0.0f, 480, Ease::Spring);
      if (fill > 0.001f) {
        dl->PushClipRect(min, ImVec2(min.x + pipW * fill, max.y), true);
        fillAccentSheen(dl, min, max, pipH * 0.5f);
        dl->PopClipRect();
      }
    }
    ImGui::Dummy(ImVec2(innerW, pipH));
  }
  gap(kCardGap + 6.4f);
  centeredText(tr("welcome.stepOf", {{"current", std::to_string(g_w.step + 1)}, {"total", std::to_string(kStepCount)}}),
               [&] {
                 TextStyle cs = t.type.caption;
                 cs.lineHeight = 1.5f;
                 cs.tabular = true;
                 return cs;
               }(),
               innerW);

  // ---- body: min-height 16rem, centred column, padding 1rem 0 ----
  gap(kCardGap);
  {
    const float bodyTop = ImGui::GetCursorScreenPos().y;
    static float lastBodyContentH = 0;
    const float minH = 256.0f;
    const float contentTop = bodyTop + 16 + std::max(0.0f, (minH - 32 - lastBodyContentH) * 0.5f);
    const float stepE = ease(Ease::Spring, stepT);
    const float dx = (g_w.forward ? 26.0f : -26.0f) * (1 - stepE);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, cardE * stepE);
    ImGui::SetCursorScreenPos(ImVec2(left + dx, contentTop));
    ImGui::BeginGroup();
    win->ContentRegionRect.Max.x = win->WorkRect.Max.x = left + dx + innerW;
    drawStepBody(left + dx, innerW);
    ImGui::EndGroup();
    ImGui::PopStyleVar();
    win->ContentRegionRect.Max.x = win->WorkRect.Max.x = left + innerW;
    const float contentH = ImGui::GetItemRectMax().y - contentTop;
    if (std::fabs(contentH - lastBodyContentH) > 0.5f) {
      lastBodyContentH = contentH;
      requestRedraw();
    }
    const float bodyH = std::max(minH, contentH + 32);
    ImGui::SetCursorScreenPos(ImVec2(left, bodyTop));
    ImGui::Dummy(ImVec2(innerW, bodyH));
  }

  if (g_w.error) {
    gap(kCardGap);
    TextStyle es = t.type.secondary;
    es.color = t.danger;
    centeredText(*g_w.error, es, innerW);
  }

  // ---- footer ----
  gap(kCardGap + 12);
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(left, std::round(p.y) + 0.5f), ImVec2(left + innerW, std::round(p.y) + 0.5f), t.hairline, 1.0f);
    ImGui::Dummy(ImVec2(innerW, 1 + 14.4f));
    const float rowY = ImGui::GetCursorScreenPos().y;
    if (g_w.step > 0) {
      if (flowButton("##back", tr("common.back"), false, g_w.saving, left)) goBack();
    } else {
      ImGui::Dummy(ImVec2(1, t.controlH));
    }
    const bool last = g_w.step == kStepCount - 1;
    const std::string label = last ? (g_w.saving ? tr("welcome.finishing") : tr("welcome.getStarted")) : tr("common.next");
    ImGui::SetCursorScreenPos(ImVec2(left, rowY));
    if (flowButton("##next", label, true, g_w.saving, left + innerW - flowButtonWidth(label, true))) {
      if (last) finish();
      else goNext();
    }
  }

  win->ContentRegionRect.Max.x = savedMax;
  win->WorkRect.Max.x = savedWork;
  ImGui::EndGroup();
  ImGui::PopStyleVar();
  const float cardH = ImGui::GetItemRectMax().y + 24 + 1 - cardY;
  if (std::fabs(cardH - g_w.lastCardH) > 0.5f && cardT >= 1.0f) {
    g_w.lastCardH = cardH;
    requestRedraw();
  }
  split.SetCurrentChannel(dl, 0);
  // .welcome__card: a raised glass panel (radius 20), scaled and faded in.
  const float s = 0.985f + 0.015f * cardE;
  const ImVec2 c((cardX + cardW * 0.5f), cardY + cardH * 0.5f);
  const ImVec2 cmin(std::round(c.x - cardW * 0.5f * s), std::round(c.y - cardH * 0.5f * s)),
      cmax(std::round(c.x + cardW * 0.5f * s), std::round(c.y + cardH * 0.5f * s));
  GlassStyle gs;
  gs.level = GlassLevel::Raised;
  gs.rounding = t.radiusXl;
  gs.opacity = cardE;
  gs.elevation = 1.0f;
  glassPanel(dl, cmin, cmax, gs);
  split.Merge(dl);
  ImGui::SetCursorScreenPos(ImVec2(vmin.x, cardY + cardH + 32.0f - 1));
  ImGui::Dummy(ImVec2(1, 1));
  ImGui::End();
}

}  // namespace shiba::ui::accounts
