// The accounts module: cloud services, the auth state machine's UI side
// (AuthContext.tsx), the profile (ProfileContext.tsx) and the auth gate
// (AuthGate.tsx). Screens in settings/, leaderboard/ and onboarding/ use this
// header; the app module only needs accounts_api.hpp.
//
// Everything here is UI-thread only unless noted. Network work runs on the
// module's worker threads and comes back through core::MainQueue.
//
// SHIBA_DEBUG_STATE (screenshot checks; documented in the agent report):
//   auth.loading, auth.login, auth.login.signup, auth.login.inapp,
//   auth.login.error, auth.login.disabled, auth.upload-prompt,
//   auth.onboarding[.language|.username|.avatar|.country|.customize],
//   account.signed-in, account.pending, account.guest, wakatime.done, wakatime.pending,
//   settings.confirm-import, settings.confirm-code-reset, settings.scroll.<px>,
//   leaderboard.sample, leaderboard.empty, leaderboard.error
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/net/auth_session.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::net {
class SupabaseClient;
class AppIconShare;
}

namespace shiba::ui::accounts {

// ---- Environment ----

// SHIBA_SCREENSHOT is set: no network, no background session resolve.
bool screenshotMode();
// SHIBA_DEBUG_STATE, "" when unset.
const std::string& debugState();
bool debugStateIs(const char* prefix);  // exact match or "<prefix>." prefix

// ---- Auth (AuthContext.tsx) ----

struct AuthView {
  net::AuthStatus status = net::AuthStatus::Loading;
  std::optional<net::AuthUser> user;
  bool reconnecting = false;
  bool signInOpen = false;
  std::optional<std::string> authError;
  bool supabaseEnabled = false;
  bool uploadPromptOpen = false;
};
const AuthView& auth();
// status === 'authenticated' && user: a confirmed session.
inline bool isSignedIn() { return auth().status == net::AuthStatus::Authenticated && auth().user.has_value(); }
// status === 'authenticated' && !user: an account whose session is pending.
inline bool isPending() { return auth().status == net::AuthStatus::Authenticated && !auth().user.has_value(); }

// Login-screen actions; `done` runs on the UI thread.
void signInWithPassword(const std::string& email, const std::string& password,
                        std::function<void(const net::SignResult&)> done);
void signUp(const std::string& email, const std::string& password, std::function<void(const net::SignResult&)> done);
void signInWithOAuth(const std::string& provider, std::function<void(const net::SignResult&)> done);
void continueAsGuest();
void openSignIn();
void closeSignIn();
void signOut();
void resolveUploadPrompt(bool upload);

// ---- Profile (ProfileContext.tsx) ----

struct ProfileView {
  std::optional<shiba::Profile> profile;
  bool loading = false;
  // Only true once the profile has actually loaded.
  bool needsOnboarding() const { return profile.has_value() && !profile->onboardedAt.has_value(); }
};
const ProfileView& profile();

using ErrorCallback = std::function<void(const std::optional<std::string>& error)>;
void updateUsername(const std::string& username, ErrorCallback done);
void updateCountry(const std::optional<std::string>& country, ErrorCallback done);
void chooseAvatarTemplate(int index, ErrorCallback done);
// Uploads the image and stores its public URL; done(error, url).
void uploadAvatar(std::string bytes, std::string contentType,
                  std::function<void(const std::optional<std::string>&, const std::optional<std::string>&)> done);
// error "taken" for a username race, "empty" for a blank username.
void completeOnboarding(const std::string& username, const std::optional<std::string>& avatarUrl,
                        const std::optional<std::string>& country, ErrorCallback done);

// ---- Avatars (assets/avatarTemplates.ts) ----

std::string templateToken(int index);
std::optional<int> templateIndex(const std::optional<std::string>& value);
// resolveAvatar(): the bundled template, or the downloaded picture (fetched on
// a worker the first time; null until it arrives). Null for no avatar.
std::shared_ptr<Texture> avatarTexture(const std::optional<std::string>& avatarUrl);
std::string initials(const std::string& name);

// ---- Shared plumbing for the screens ----

// The Supabase client when the build is configured, else null.
net::SupabaseClient* supabase();
// The shared app-icon cache (appIconShare.ts); null when not configured or in
// screenshot mode. Thread-safe.
std::shared_ptr<net::AppIconShare> appIconShare();
// Runs `fn` on one of the module's worker threads.
void runAsync(std::function<void()> fn);
// Opens a URL in the browser (SDL_OpenURL).
bool openUrl(const std::string& url);
// Native file dialogs (SDL); the callback runs on the UI thread with the chosen
// path, or nullopt when cancelled.
struct FileFilter {
  const char* name;
  const char* pattern;  // "png;jpg;jpeg"
};
void showOpenFileDialog(std::vector<FileFilter> filters, std::function<void(std::optional<std::string>)> done);
void showSaveFileDialog(std::vector<FileFilter> filters, const std::string& defaultName,
                        std::function<void(std::optional<std::string>)> done);

// Brings the UI's copies up to date after an import or identity switch.
void reloadSettingsFromStore();

// Login and onboarding screens (accounts/login_screen.cpp, onboarding/).
void drawLoginScreen();
void drawWelcomeScreen();

}  // namespace shiba::ui::accounts
