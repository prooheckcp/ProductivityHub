// auth/AuthGate.tsx: what the main window renders. A blank backdrop while the
// identity resolves, the login screen when sign-in is needed, the welcome flow
// for a brand-new account, or the app. The first-login "upload local data?"
// prompt can appear over any of them.
//
// Installed into ui::app().drawGate at static-initialisation time, so the gate
// works without the app module calling anything; it also runs initAccounts()
// on the first frame when the app has not done so already.
#include <imgui.h>

#include "accounts.hpp"
#include "accounts_api.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/app_layout.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/widgets/modal.hpp"

namespace shiba::ui::accounts {

void resetLoginScreen();
void resetWelcomeScreen();

namespace {

void drawUploadPrompt() {
  if (!auth().uploadPromptOpen) return;
  bool open = true;
  const ConfirmResult r = confirmDialog(tr("auth.uploadPromptTitle"), tr("auth.uploadPromptBody"), &open, tr("auth.upload"), false);
  if (r == ConfirmResult::Confirmed) resolveUploadPrompt(true);
  else if (r == ConfirmResult::Cancelled) resolveUploadPrompt(false);
}

void drawLoadingBackdrop() {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const GradientStop stops[] = {{hex("#0b0b13"), 0.0f}, {hex("#0a0a10"), 0.45f}, {hex("#0d0a15"), 1.0f}};  // login backdrop base
  drawLinearGradient(ImGui::GetBackgroundDrawList(), vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), 140.0f,
                     stops);
}

enum class Shown { App, Loading, Login, Welcome };
Shown g_lastShown = Shown::App;

bool drawGate() {
  initAccounts();
  // Screenshot runs show the app unless a debug state asks for an auth screen,
  // so the other screens' checks never land on the login screen.
  if (screenshotMode() && !debugStateIs("auth")) return false;

  const AuthView& a = auth();
  Shown shown = Shown::App;
  if (a.status == net::AuthStatus::Loading) shown = Shown::Loading;
  else if (a.status == net::AuthStatus::NeedsAuth) shown = Shown::Login;
  // A brand-new account collects language, username, picture and country before
  // the app is reachable. Guests have no profile row, so never see this.
  else if (a.status == net::AuthStatus::Authenticated && profile().needsOnboarding()) shown = Shown::Welcome;

  if (shown != g_lastShown) {
    if (g_lastShown == Shown::Login) resetLoginScreen();
    if (g_lastShown == Shown::Welcome) resetWelcomeScreen();
    g_lastShown = shown;
  }

  switch (shown) {
    case Shown::Loading:
      drawLoadingBackdrop();
      break;
    case Shown::Login:
      drawLoginScreen();
      break;
    case Shown::Welcome:
      drawWelcomeScreen();
      break;
    case Shown::App:
      if (!a.uploadPromptOpen) return false;
      drawAppLayout();
      break;
  }
  drawUploadPrompt();
  return true;
}

const bool kGateInstalled = [] {
  app().drawGate = drawGate;
  return true;
}();

}  // namespace
}  // namespace shiba::ui::accounts
