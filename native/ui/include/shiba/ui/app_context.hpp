// The UI's one singleton (native/ARCHITECTURE.md section 8): the settings copy
// the interface renders from, plus the few pieces of shell state the React app
// kept in context providers or localStorage. Wave C adds the store handles.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "shiba/core/models.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

// What the sidebar's UserChip shows (UserChip.tsx); auth fills it in later.
struct UserChipInfo {
  std::string name = "Guest";
  std::string subtitle = "Local only";
  std::shared_ptr<Texture> avatar;  // null: initials
  bool isGuest = true;
};

class AppContext {
 public:
  static AppContext& instance();

  // ---- Settings (ThemeContext.tsx) ----
  const AppSettings& settings() const { return settings_; }
  // Replaces the whole copy (load from the store, identity switch) and applies
  // theme, font and language. Does not call onSettingsChanged.
  void loadSettings(const AppSettings& s);
  // The setters apply live and then call onSettingsChanged so the owner can persist.
  void setBackgroundGradient(const std::string& id);  // refused when locked
  void setFont(FontChoice font);
  void setTextColor(std::optional<std::string> color);
  void setLanguage(std::optional<std::string> language);  // nullopt: follow the system

  // The theme that actually renders: a stored id is only a request, so a theme
  // this account has not unlocked falls back to the default.
  const Gradient& backgroundGradient() const;
  // The language being rendered (preference ?? system).
  const std::string& language() const;

  std::set<std::string> unlockedAchievementIds;
  bool achievementsLoaded = false;
  void setUnlockedAchievements(std::set<std::string> ids);

  // ---- Shell state (AppLayout.tsx localStorage keys) ----
  bool sidebarCollapsed = false;  // 'sidebarCollapsed'
  bool wallpaperOnly = false;     // 'wallpaperOnly'

  UserChipInfo user;

  // ---- Hooks wired by the app ----
  std::function<void(const AppSettings&)> onSettingsChanged;
  std::function<void()> onSignIn;   // UserChip "Sign in"
  std::function<void()> onSignOut;  // UserChip "Log out"

  // SHIBA_USER_DATA_DIR or the platform default.
  std::string userDataDir;

  // ---- Data (Wave C) ----
  // The active identity's stores, opened by the app before the first frame. Screens
  // call the core store functions with *db(): `core::listTimers(*app().db())`.
  // db() may be null only if opening failed (screens then show an empty state).
  // Subscribe to core::EventBus topics to refresh cached data.
  core::StoreContext* stores = nullptr;
  std::shared_ptr<core::Database> db() const { return stores ? stores->db() : nullptr; }

  // Full-window gate drawn instead of the app layout while it returns true
  // (login screen, onboarding). Set by the accounts module.
  std::function<bool()> drawGate;

 private:
  AppContext() = default;
  void apply();
  void changed();
  AppSettings settings_;
  std::string language_ = "en";
};

inline AppContext& app() { return AppContext::instance(); }

}  // namespace shiba::ui
