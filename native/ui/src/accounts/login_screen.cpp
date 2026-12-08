// auth/LoginScreen.tsx + LoginScreen.css. Deliberately theme-independent: a
// fixed light backdrop and a clean white card, whatever the app theme is.
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

#include "accounts.hpp"
#include "styled_controls.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"

namespace shiba::ui::accounts {
namespace {

// .login custom properties
const ImU32 kAccent = hex("#6366f1");
const ImU32 kAccent2 = hex("#8b5cf6");
const ImU32 kBorder = hex("#e6e6ec");
const ImU32 kSunken = hex("#f4f4f7");
const ImU32 kText = hex("#1a1a1f");
const ImU32 kText2 = hex("#55555f");
const ImU32 kText3 = hex("#9a9aa4");
const ImU32 kWhite = IM_COL32_WHITE;

constexpr float kCardMaxW = 400.0f;
constexpr float kPadTop = 34.0f, kPadX = 30.0f, kPadBottom = 26.0f, kGap = 18.0f;

enum class Mode { SignIn, SignUp };

struct LoginState {
  Mode mode = Mode::SignIn;
  std::string email, password, confirm;
  bool showPassword = false;
  bool busy = false;
  std::optional<std::string> error;
  std::optional<std::string> notice;
  double fieldsShownAt = -10.0;  // keyed remount: the fields' entrance animation
  float lastCardH = 560.0f;
  bool debugApplied = false;
};
LoginState g_login;

void switchMode(Mode next) {
  g_login.mode = next;
  g_login.error.reset();
  g_login.notice.reset();
  g_login.confirm.clear();
  g_login.fieldsShownAt = ImGui::GetTime();
}

void onSubmit() {
  if (g_login.busy) return;
  g_login.error.reset();
  g_login.notice.reset();
  // The browser's `required` / `minLength=6` validation, as inline errors.
  if (trim(g_login.email).empty() || g_login.email.find('@') == std::string::npos) {
    g_login.error = "Please enter a valid email address.";
    return;
  }
  if (utf8Length(g_login.password) < 6) {
    g_login.error = "Password must be at least 6 characters.";
    return;
  }
  if (g_login.mode == Mode::SignUp && g_login.password != g_login.confirm) {
    g_login.error = "Passwords do not match.";
    return;
  }
  g_login.busy = true;
  auto done = [](const net::SignResult& r) {
    g_login.busy = false;
    if (r.error) {
      g_login.error = r.error;
    } else if (r.needsConfirmation) {
      g_login.notice = "Check your inbox to confirm your email, then sign in.";
      g_login.mode = Mode::SignIn;
      g_login.fieldsShownAt = ImGui::GetTime();
    }
    requestRedraw();
  };
  if (g_login.mode == Mode::SignIn) signInWithPassword(g_login.email, g_login.password, done);
  else signUp(g_login.email, g_login.password, done);
}

void onOAuth(const std::string& provider) {
  if (g_login.busy) return;
  g_login.error.reset();
  g_login.notice = "Opening your browser to continue…";
  signInWithOAuth(provider, [](const net::SignResult& r) {
    if (r.error) {
      g_login.notice.reset();
      g_login.error = r.error;
    }
    requestRedraw();
  });
}

// .login__social / .login__guest: full-width bordered row, icon + label centred.
bool rowButton(const char* id, std::optional<IconId> icon, float iconSize, const std::string& label, ImU32 color,
               float width, bool disabled) {
  const float h = 14.0f * 1.5f + 20.0f + 2.0f;  // padding 10px 14px, 14px/1.5, border
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  BoxState s = boxButton(id, ImVec2(width, h), disabled);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiID hid = ImGui::GetID(id);
  const float hoverT = tween(hid, s.hovered ? 1.0f : 0.0f, 150, Ease::Ease);
  const float dy = s.held ? 1.0f : 0.0f;  // :active translateY(1px)
  const float a = disabled ? 0.6f : 1.0f;
  const ImVec2 min(pos.x, pos.y + dy), max(pos.x + width, pos.y + h + dy);
  dl->AddRectFilled(min, max, withAlpha(mix(kSunken, kWhite, hoverT), a), 10.0f);
  dl->AddRect(min, max, withAlpha(mix(hex("#d7d7df"), kBorder, hoverT), a), 10.0f, 1.0f);
  const float tw = textSize(label, 14.0f, 600).x;
  const float cw = tw + (icon ? iconSize + 10.0f : 0.0f);
  float x = pos.x + (width - cw) * 0.5f;
  const float lineTop = min.y + 11.0f;
  if (icon) {
    drawIcon(dl, *icon, ImVec2(x, lineTop + (21.0f - iconSize) * 0.5f), iconSize, withAlpha(color, a));
    x += iconSize + 10.0f;
  }
  drawText(dl, ImVec2(x, lineTop), label, TextStyle{14.0f, 600, withAlpha(color, a), 1.5f});
  return s.clicked;
}

// .login__submit: the .btn box with the login gradient.
bool submitButton(const std::string& label, float width, bool disabled) {
  const float h = 13.0f * 1.4f + 14.0f + 2.0f;
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  BoxState s = boxButton("##login-submit", ImVec2(width, h), disabled);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiID hid = ImGui::GetID("##login-submit");
  const float lift = tween(hid, s.hovered && !s.held ? -2.0f : 0.0f, 160, Ease::Spring);
  const float hoverT = tween(hid + 1, s.hovered ? 1.0f : 0.0f, 160, Ease::Ease);
  const float a = disabled ? 0.5f : 1.0f;
  const ImVec2 min(pos.x, pos.y + lift), max(pos.x + width, pos.y + h + lift);
  if (hoverT > 0) drawShadow(dl, min, max, 10.0f, Shadow{6.0f, 20.0f, rgba(15, 15, 20, 0.08f * hoverT)});
  // filter: brightness(1.05) on hover, opacity .88 from .btn--primary:hover.
  const ImU32 from = mix(IM_COL32_WHITE, kAccent, 0.05f * hoverT), to = mix(IM_COL32_WHITE, kAccent2, 0.05f * hoverT);
  const float op = a * (1.0f - 0.12f * hoverT);
  fillGradient(dl, min, max, 10.0f, 135.0f, withAlpha(from, op), withAlpha(to, op));
  const float tw = textSize(label, 13.0f, 550).x;
  drawText(dl, ImVec2(pos.x + (width - tw) * 0.5f, min.y + 8.0f), label, TextStyle{13.0f, 550, withAlpha(kWhite, op), 1.4f});
  return s.clicked;
}

InputStyle loginInputStyle(const char* placeholder, bool password, float rightPad = 0.0f) {
  InputStyle st;
  st.placeholder = placeholder;
  st.password = password;
  st.fontSize = 13.0f;  // font: inherit from the 13px label
  st.fontWeight = 400;
  st.padding = ImVec2(12.0f, 10.0f);
  st.radius = 10.0f;
  st.background = kWhite;
  st.border = kBorder;
  st.focusBorder = kAccent;
  st.focusRing = rgba(99, 102, 241, 0.15f);
  st.textColor = kText;
  st.rightPad = rightPad;
  return st;
}

// One .login__field: label, gap 6, input (+ reveal button). Returns true on Enter.
bool field(const char* label, const char* id, std::string* value, const char* placeholder, bool password, bool reveal,
           float width) {
  text(label, TextStyle{13.0f, 600, kText2, 1.5f});
  gap(6);
  InputStyle st = loginInputStyle(placeholder, password && !g_login.showPassword, reveal ? 42.0f : 0.0f);
  st.width = width;
  bool submitted = false;
  const ImVec2 p = ImGui::GetCursorScreenPos();
  styledInput(id, value, st, &submitted);
  if (reveal) {
    const float h = styledInputHeight(st);
    const ImVec2 bpos(p.x + width - 6.0f - 30.0f, p.y + (h - 30.0f) * 0.5f);
    const ImVec2 back = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(bpos);
    BoxState s = boxButton("##reveal", ImVec2(30, 30));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (s.hovered) dl->AddRectFilled(bpos, ImVec2(bpos.x + 30, bpos.y + 30), kSunken, 7.0f);
    drawIcon(dl, g_login.showPassword ? IconId::EyeOff : IconId::Eye, ImVec2(bpos.x + 6.5f, bpos.y + 6.5f), 17.0f,
             s.hovered ? kText2 : kText3);
    if (s.hovered) {
      ImGui::SetTooltip("%s", g_login.showPassword ? "Hide password" : "Show password");
    }
    if (s.clicked) g_login.showPassword = !g_login.showPassword;
    ImGui::SetCursorScreenPos(back);
  }
  return submitted;
}

}  // namespace

void drawLoginScreen() {
  if (!g_login.debugApplied) {
    g_login.debugApplied = true;
    if (debugState() == "auth.login.signup") {
      g_login.mode = Mode::SignUp;
      g_login.email = "shiba@example.com";
    }
  }
  const AuthView& a = auth();
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const ImVec2 vmin = vp->Pos, vmax(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
  // background: linear-gradient(140deg, #eef0f6 0%, #e7e9f3 45%, #efe9f6 100%)
  const GradientStop stops[] = {{hex("#eef0f6"), 0.0f}, {hex("#e7e9f3"), 0.45f}, {hex("#efe9f6"), 1.0f}};
  drawLinearGradient(ImGui::GetBackgroundDrawList(), vmin, vmax, 140.0f, stops);

  ImGui::SetNextWindowPos(vmin);
  ImGui::SetNextWindowSize(vp->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("##login", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImGui::PopStyleVar();

  const float cardW = std::min(kCardMaxW, vp->Size.x - 64.0f);
  const float innerW = cardW - 2 * kPadX - 2;
  // align-items/justify-content: center, padding 32px; scrolls when taller.
  const float scrollY = ImGui::GetScrollY();
  const float cardX = vmin.x + (vp->Size.x - cardW) * 0.5f;
  const float cardY = vmin.y + std::max(32.0f, (vp->Size.y - g_login.lastCardH) * 0.5f) - scrollY;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImDrawListSplitter split;
  split.Split(dl, 2);
  split.SetCurrentChannel(dl, 1);

  const float left = cardX + 1 + kPadX;
  ImGui::SetCursorScreenPos(ImVec2(left, cardY + 1 + kPadTop));
  ImGui::BeginGroup();
  ImGui::PushItemWidth(innerW);
  ImGuiWindow* win = ImGui::GetCurrentWindow();
  const float savedMax = win->ContentRegionRect.Max.x, savedWork = win->WorkRect.Max.x;
  win->ContentRegionRect.Max.x = win->WorkRect.Max.x = left + innerW;

  // ---- .login__brand: logo 56, gap 10, wordmark 22px high, margin-bottom 2 ----
  {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (auto logo = image(ImageId::Logo))
      drawImage(dl, *logo, ImVec2(p.x + (innerW - 56) * 0.5f, p.y), ImVec2(p.x + (innerW + 56) * 0.5f, p.y + 56),
                ImageFit::Contain);
    if (auto word = image(ImageId::LogoText)) {
      const ImVec2 sz = word->size();
      const float w = sz.y > 0 ? 22.0f * sz.x / sz.y : 100.0f;
      drawImage(dl, *word, ImVec2(p.x + (innerW - w) * 0.5f, p.y + 66), ImVec2(p.x + (innerW + w) * 0.5f, p.y + 88),
                ImageFit::Contain);
    }
    ImGui::Dummy(ImVec2(innerW, 56 + 10 + 22 + 2));
  }

  if (a.supabaseEnabled) {
    gap(kGap);
    // ---- .login__tabs: sunken track, sliding white pill ----
    {
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const float tabH = 16.0f + 14.0f * 1.5f;
      const ImVec2 tmax(p.x + innerW, p.y + tabH + 8);
      dl->AddRectFilled(p, tmax, kSunken, 11.0f);
      const float tabW = (innerW - 8) / 2.0f;
      const float pos = tween(ImGui::GetID("##login-tabs"), g_login.mode == Mode::SignUp ? 1.0f : 0.0f, 260, Ease::EaseInOut);
      const ImVec2 imin(p.x + 4 + tabW * pos, p.y + 4), imax(imin.x + tabW, p.y + 4 + tabH);
      drawShadow(dl, imin, imax, 8.0f, Shadow{1.0f, 3.0f, rgba(0, 0, 0, 0.1f)});
      dl->AddRectFilled(imin, imax, kWhite, 8.0f);
      const char* labels[2] = {"Sign in", "Create account"};
      for (int i = 0; i < 2; ++i) {
        const ImVec2 tp(p.x + 4 + tabW * i, p.y + 4);
        ImGui::SetCursorScreenPos(tp);
        ImGui::PushID(i);
        BoxState s = boxButton("##tab", ImVec2(tabW, tabH));
        ImGui::PopID();
        if (s.clicked) switchMode(i == 0 ? Mode::SignIn : Mode::SignUp);
        const bool active = static_cast<int>(g_login.mode) == i;
        const float tw = textSize(labels[i], 14.0f, 600).x;
        drawText(dl, ImVec2(tp.x + (tabW - tw) * 0.5f, tp.y + 8), labels[i], TextStyle{14.0f, 600, active ? kText : kText2, 1.5f});
      }
      ImGui::SetCursorScreenPos(p);
      ImGui::Dummy(ImVec2(innerW, tabH + 8));
    }
    gap(kGap);

    // ---- .login__form ----
    {
      // login-fields-in: 280ms fade + 6px rise, cubic-bezier(.22, 1, .36, 1).
      const float t = std::clamp(static_cast<float>((ImGui::GetTime() - g_login.fieldsShownAt) * 1000.0 / 280.0), 0.0f, 1.0f);
      if (t < 1.0f) requestRedraw();
      const float e = 1.0f - std::pow(1.0f - t, 4.0f);
      const float rise = 6.0f * (1.0f - e);
      ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.0f + e);
      const float fieldsTop = ImGui::GetCursorScreenPos().y;
      ImGui::SetCursorScreenPos(ImVec2(left, fieldsTop + rise));
      bool enter = false;
      enter |= field("Email", "##email", &g_login.email, "you@example.com", false, false, innerW);
      gap(14);
      ImGui::PushID("pw");
      enter |= field("Password", "##password", &g_login.password, "••••••••", true, true, innerW);
      ImGui::PopID();
      if (g_login.mode == Mode::SignUp) {
        gap(14);
        ImGui::PushID("confirm");
        enter |= field("Confirm password", "##confirm", &g_login.confirm, "••••••••", true, false, innerW);
        ImGui::PopID();
      }
      ImGui::PopStyleVar();
      gap(-rise);
      if (enter) onSubmit();

      const std::optional<std::string>& err = g_login.error ? g_login.error : a.authError;
      if (err) {
        gap(14);
        text(*err, TextStyle{13.0f, 400, hex("#d13438"), 1.5f, true});
      }
      if (g_login.notice) {
        gap(14);
        TextStyle ns{13.0f, 400, kText2, 1.5f, true};
        ns.align = 0.5f;
        text(*g_login.notice, ns);
      }
      gap(14 + 2);  // margin-top: 2px
      const std::string label = g_login.busy ? "Please wait…" : g_login.mode == Mode::SignIn ? "Sign in" : "Create account";
      if (submitButton(label, innerW, g_login.busy)) onSubmit();
    }
    gap(kGap);

    // ---- .login__divider ----
    {
      const ImVec2 p = ImGui::GetCursorScreenPos();
      const float lh = 12.0f * 1.5f;
      const float tw = textSize("or", 12.0f, 400).x;
      const float lineW = (innerW - tw - 24.0f) * 0.5f;
      dl->AddRectFilled(ImVec2(p.x, p.y + lh * 0.5f), ImVec2(p.x + lineW, p.y + lh * 0.5f + 1), kBorder);
      dl->AddRectFilled(ImVec2(p.x + innerW - lineW, p.y + lh * 0.5f), ImVec2(p.x + innerW, p.y + lh * 0.5f + 1), kBorder);
      drawText(dl, ImVec2(p.x + lineW + 12.0f, p.y), "or", TextStyle{12.0f, 400, kText3, 1.5f});
      ImGui::Dummy(ImVec2(innerW, lh));
    }
    gap(kGap);

    // ---- .login__socials ----
    if (rowButton("##google", IconId::Google, 18.0f, "Continue with Google", kText, innerW, g_login.busy)) onOAuth("google");
    gap(10);
    if (rowButton("##github", IconId::GitHub, 18.0f, "Continue with GitHub", kText, innerW, g_login.busy)) onOAuth("github");
  } else {
    gap(kGap);
    TextStyle ns{13.0f, 400, kText2, 1.5f, true};
    ns.align = 0.5f;
    text("Account sync isn’t configured in this build. You can still use everything offline as a guest.", ns);
  }

  gap(kGap + 2);  // .login__guest margin-top: 2px
  if (a.signInOpen) {
    // Opened from inside the app: go back to it unchanged. "Continue as guest"
    // here would move an account's tracking into the guest folder.
    if (rowButton("##back", std::nullopt, 0, "Back to the app", kText2, innerW, g_login.busy)) closeSignIn();
  } else {
    if (rowButton("##guest", IconId::User, 16.0f, "Continue as guest", kText2, innerW, g_login.busy)) {
      g_login.busy = true;
      continueAsGuest();
    }
    gap(kGap);
    TextStyle hs{11.0f, 400, kText3, 1.5f, true};
    hs.align = 0.5f;
    text("Guest data stays on this computer and is never uploaded.", hs);
  }

  win->ContentRegionRect.Max.x = savedMax;
  win->WorkRect.Max.x = savedWork;
  ImGui::PopItemWidth();
  ImGui::EndGroup();
  const float contentBottom = ImGui::GetItemRectMax().y;
  // Rounded, with a 1px dead band: the card is centred on its own height, and
  // sub-pixel rounding of that position used to make the height oscillate.
  const float cardH = std::round(contentBottom + kPadBottom + 1 - cardY);
  if (std::fabs(cardH - g_login.lastCardH) > 1.0f) {
    g_login.lastCardH = cardH;
    requestRedraw();
  }

  // .login__card: white, 1px border, radius 20, two shadows.
  split.SetCurrentChannel(dl, 0);
  const ImVec2 cmin(cardX, cardY), cmax(cardX + cardW, cardY + cardH);
  drawShadow(dl, cmin, cmax, 20.0f, Shadow{20.0f, 60.0f, rgba(30, 30, 60, 0.14f)});
  drawShadow(dl, cmin, cmax, 20.0f, Shadow{2.0f, 6.0f, rgba(30, 30, 60, 0.06f)});
  dl->AddRectFilled(cmin, cmax, kWhite, 20.0f);
  dl->AddRect(cmin, cmax, kBorder, 20.0f, 1.0f);
  split.Merge(dl);

  // Page height for scrolling: padding 32 below the card.
  ImGui::SetCursorScreenPos(ImVec2(vmin.x, cmax.y + 32.0f - 1));
  ImGui::Dummy(ImVec2(1, 1));
  ImGui::End();
}

// Leaving the login screen resets it (the React component unmounts).
void resetLoginScreen() { g_login = LoginState{}; }

}  // namespace shiba::ui::accounts
