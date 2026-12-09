// features/settings/AccountSettings.tsx + AccountSettings.css.
#include <SDL3/SDL.h>

#include <fstream>
#include <sstream>

#include "../../accounts/accounts.hpp"
#include "../../accounts/styled_controls.hpp"
#include "../../widgets/util.hpp"
#include "settings_parts.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::settings {
namespace {

struct AccountState {
  std::string username;
  std::string syncedFor;  // the profile username the field was last reset to
  bool saving = false;
  std::optional<std::string> message;
  std::optional<std::string> error;
};
AccountState g_acc;

void setResult(const std::optional<std::string>& err, const char* ok) {
  if (err) g_acc.error = err;
  else g_acc.message = ok;
  requestRedraw();
}

std::optional<std::string> detectedCountry() {
  int count = 0;
  SDL_Locale** locales = SDL_GetPreferredLocales(&count);
  std::optional<std::string> out;
  if (locales && count > 0 && locales[0]) {
    std::string tag = locales[0]->language ? locales[0]->language : "";
    if (locales[0]->country) tag += std::string("-") + locales[0]->country;
    out = core::countryFromLocaleTag(tag);
  }
  if (locales) SDL_free(locales);
  return out;
}

void pickAvatar() {
  accounts::showOpenFileDialog({{"Images", "png;jpg;jpeg;gif;webp;bmp"}}, [](std::optional<std::string> path) {
    if (!path) return;
    std::ifstream in(*path, std::ios::binary);
    if (!in) return;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string ext = path->substr(path->find_last_of('.') + 1);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string type = ext == "png" ? "image/png" : ext == "gif" ? "image/gif" : ext == "webp" ? "image/webp"
                                        : ext == "bmp" ? "image/bmp" : "image/jpeg";
    g_acc.error.reset();
    g_acc.message.reset();
    accounts::uploadAvatar(ss.str(), type, [](const std::optional<std::string>& err, const std::optional<std::string>&) {
      setResult(err, "Profile picture updated.");
    });
  });
}

// .account__input: a 34px sunken-glass control (DESIGN.md "textInput").
accounts::InputStyle accountInputStyle() {
  const Tokens& t = tokens();
  accounts::InputStyle st;
  st.fontSize = t.type.body.size;
  st.padding = ImVec2(12.0f, (t.controlH - 2 - st.fontSize * st.lineHeight) * 0.5f);
  st.radius = t.radiusMd;
  st.maxLength = 32;
  st.placeholder = "Pick a username";
  return st;
}

}  // namespace

void accountSettingsCard() {
  const Tokens& t = tokens();
  const accounts::AuthView& a = accounts::auth();
  const auto& prof = accounts::profile();
  const std::string profileName = prof.profile && prof.profile->username ? *prof.profile->username : "";
  if (g_acc.syncedFor != profileName) {
    // useEffect(() => setUsername(profile?.username ?? ''), [profile?.username])
    g_acc.syncedFor = profileName;
    g_acc.username = profileName;
  }

  beginCard("account", CardOptions{});
  sectionTitle(IconId::User, 16.0f, tr("account.title"));

  if (!accounts::isSignedIn()) {
    const bool pending = a.status == net::AuthStatus::Authenticated;
    sectionDescription(pending
                           ? "Couldn’t reach the server to confirm your sign-in. Tracking keeps saving to your account on "
                             "this computer, and sync resumes once the connection is back. You can also sign in again."
                           : "You’re using Shiba Track as a guest — your data stays on this computer only. Sign in or "
                             "create an account to back it up and sync your stats and theme across devices.");
    // .settings__data-actions margin-top 14 collapses into the description's 18px.
    if (button(std::string(pending ? "Sign in again" : "Sign in / create account") + "##signin",
               ButtonOptions{ButtonVariant::Primary}))
      accounts::openSignIn();
    endCard();
    gap(16);
    return;
  }

  const std::string email = a.user->email.value_or("");
  const std::string displayName = !profileName.empty() ? profileName : !email.empty() ? email : "Account";
  sectionDescription(
      "Your stats and theme sync to this account automatically. Machine-specific settings (launch at login, the "
      "floating overlay) always stay on this device.");

  ImDrawList* dl = ImGui::GetWindowDrawList();
  // ---- .account__identity: margin 4px 0 8px (the 4px collapses into 18px), gap 16 ----
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    accounts::BoxState s = accounts::boxButton("##avatar", ImVec2(64, 64));
    const ImVec2 min = p, max(p.x + 64, p.y + 64);
    dl->AddCircleFilled(ImVec2(p.x + 32, p.y + 32), 32, t.accentSoft, 48);
    auto tex = accounts::avatarTexture(prof.profile ? prof.profile->avatarUrl : std::nullopt);
    if (tex) {
      drawImage(dl, *tex, min, max, ImageFit::Cover, 32.0f);
    } else {
      const std::string ini = accounts::initials(displayName);
      TextStyle is = t.type.stat;
      is.color = detail::lerpColor(t.accentText, t.textPrimary, t.dark ? 0.7f : 0.0f);  // ink on accentSoft
      const ImVec2 isz = textSize(ini, is);
      drawText(dl, ImVec2(std::round(p.x + 32 - isz.x * 0.5f), std::round(p.y + 32 - isz.y * 0.5f)), ini, is);
    }
    // A hairline ring keeps the picture crisp on glass.
    dl->AddCircle(ImVec2(p.x + 32, p.y + 32), 32, t.border, 48, 1.0f);
    const float editT = tween(ImGui::GetID("##avatar-edit"), s.hovered ? 1.0f : 0.0f, 120, Ease::Ease);
    if (editT > 0) {
      // .account__avatar-edit: bottom strip, clipped by the circle.
      const float stripH = 10.0f * 1.5f + 6;
      dl->PushClipRect(ImVec2(min.x, max.y - stripH), max, true);
      dl->AddCircleFilled(ImVec2(p.x + 32, p.y + 32), 32, withAlpha(setAlpha(t.scrim, 0.55f), editT), 48);
      dl->PopClipRect();
      TextStyle us = t.type.label;
      us.size = 10.0f;
      us.uppercase = false;
      us.letterSpacing = 0.2f;
      us.color = withAlpha(setAlpha(t.glassHighlight, 1.0f), editT);
      const float tw = textSize("Upload", us).x;
      drawText(dl, ImVec2(std::round(p.x + 32 - tw * 0.5f), max.y - stripH + 3), "Upload", us);
    }
    if (s.hovered) tooltip("Upload a profile picture");
    if (s.clicked) pickAvatar();
    // .account__email
    const float tx = p.x + 64 + 16;
    const float blockH = 12.0f * 1.5f + 2 + 14.0f * 1.5f;
    const float ty = p.y + (64 - blockH) * 0.5f;
    TextStyle cap = t.type.caption;
    cap.lineHeight = 1.5f;
    TextStyle em = t.type.heading;
    em.lineHeight = 1.4f;
    const float blockH2 = lineBox(cap) + 2 + lineBox(em);
    const float ty2 = std::round(p.y + (64 - blockH2) * 0.5f);
    drawText(dl, ImVec2(tx, ty2), "Signed in as", cap);
    drawText(dl, ImVec2(tx, ty2 + lineBox(cap) + 2), ellipsize(email, ImGui::GetContentRegionAvail().x - 80, em), em);
    (void)ty;
  }
  gap(8);

  // ---- picture templates ----
  sectionLabel(tr("account.picture"));
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const auto selected = accounts::templateIndex(prof.profile ? prof.profile->avatarUrl : std::nullopt);
    for (int i = 0; i < 6; ++i) {
      const ImVec2 bp(p.x + i * 66, p.y);
      ImGui::SetCursorScreenPos(bp);
      ImGui::PushID(i);
      accounts::BoxState s = accounts::boxButton("##tpl", ImVec2(56, 56));
      ImGui::PopID();
      const float sc = s.held ? 0.95f : 1.0f;
      const ImVec2 c(bp.x + 28, bp.y + 28);
      const float r = 28 * sc;
      const bool sel = selected && *selected == i;
      dl->AddCircleFilled(c, r, t.fillSubtle, 48);
      if (auto tex = avatarTemplate(i)) drawImage(dl, *tex, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), ImageFit::Cover, r);
      const float hv = tween(ImGui::GetID(i + 7300), s.hovered ? 1.0f : 0.0f, 140, Ease::Ease);
      if (sel) {
        // Selected: accent ring + soft focus ring outside it.
        dl->AddCircle(c, r + 2.5f, t.focusRing, 48, 3.0f);
        dl->AddCircle(c, r, setAlpha(t.accentText, 0.9f), 48, 2.0f);  // strokes inside (ImGui 1.92.8)
      } else {
        dl->AddCircle(c, r, detail::lerpColor(t.border, t.inputBorderHover, hv), 48, 1.0f + hv);
      }
      if (s.hovered) tooltip(("Template " + std::to_string(i + 1)).c_str());
      if (s.clicked) {
        g_acc.error.reset();
        g_acc.message.reset();
        accounts::chooseAvatarTemplate(i, [](const std::optional<std::string>& err) { setResult(err, "Profile picture updated."); });
      }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(6 * 66 - 10, 56));
  }
  gap(4);

  // ---- username ----
  sectionLabel(tr("account.username"));
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const std::string saveLabel = g_acc.saving ? "Saving…" : "Save";
    ButtonOptions bo;
    bo.disabled = g_acc.saving || accounts::trim(g_acc.username) == profileName;
    const ImVec2 bs = buttonSize(saveLabel, bo);
    accounts::InputStyle st = accountInputStyle();
    st.width = ImGui::GetContentRegionAvail().x - bs.x - space::x2;
    accounts::styledInput("##username", &g_acc.username, st);
    const float ih = accounts::styledInputHeight(st);
    ImGui::SetCursorScreenPos(ImVec2(p.x + st.width + space::x2, std::round(p.y + (ih - bs.y) * 0.5f)));
    if (button(saveLabel + "##save-username", bo)) {
      g_acc.saving = true;
      g_acc.error.reset();
      g_acc.message.reset();
      accounts::updateUsername(g_acc.username, [](const std::optional<std::string>& err) {
        g_acc.saving = false;
        setResult(err, "Username saved.");
      });
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + ih));
    ImGui::Dummy(ImVec2(1, 0));
  }

  // ---- country ----
  sectionLabel(tr("account.country"));
  {
    std::vector<accounts::SelectOption> opts;
    const auto detected = detectedCountry();
    // (countryFlag() needs a colour-emoji font; the detected country is named.)
    opts.push_back({"", detected ? "Not set (detected " + core::countryName(detected) + ")" : std::string("Not set")});
    for (const auto& c : core::countries()) opts.push_back({c.code, c.name});
    std::string value = prof.profile && prof.profile->country ? *prof.profile->country : "";
    accounts::SelectStyle ss;
    ss.fontSize = t.type.body.size;
    ss.padding = ImVec2(12.0f, (t.controlH - 2 - ss.fontSize * 1.2f) * 0.5f);
    if (accounts::nativeSelect("##country", &value, opts, ss)) {
      g_acc.error.reset();
      g_acc.message.reset();
      accounts::updateCountry(value.empty() ? std::nullopt : std::optional<std::string>(value),
                              [](const std::optional<std::string>& err) { setResult(err, "Country saved."); });
    }
  }
  gap(6);
  {
    TextStyle hs = t.type.caption;
    hs.wrap = true;
    text("Used for the country filter on the coding leaderboards.", hs);
  }

  if (g_acc.message) statusLine(*g_acc.message);
  if (g_acc.error) {
    gap(6);
    TextStyle es = t.type.secondary;
    es.color = t.danger;
    es.wrap = true;
    text(*g_acc.error, es);
  }

  gap(14);  // .account__logout margin-top
  ButtonOptions lo;
  lo.variant = ButtonVariant::Danger;
  lo.icon = IconId::LogOut;
  lo.iconSize = 16.0f;
  if (button(tr("auth.signOut") + "##signout", lo)) accounts::signOut();
  endCard();
  gap(space::x4);
}

}  // namespace shiba::ui::settings
