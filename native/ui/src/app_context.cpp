#include "shiba/ui/app_context.hpp"

#include "shiba/ui/fonts.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/redraw.hpp"

namespace shiba::ui {

AppContext& AppContext::instance() {
  static AppContext ctx;
  return ctx;
}

void AppContext::apply() {
  applyTheme(backgroundGradient(), settings_.textColor);
  setFontChoice(settings_.font);
  language_ = resolveLanguage(settings_.language ? &*settings_.language : nullptr);
  ui::setLanguage(language_);
  setFontLanguage(language_);
  requestRedraw();
}

void AppContext::changed() {
  apply();
  if (onSettingsChanged) onSettingsChanged(settings_);
}

void AppContext::loadSettings(const AppSettings& s) {
  settings_ = s;
  // A saved theme that has since been retired resolves to its successor.
  settings_.backgroundGradient = resolveGradientId(settings_.backgroundGradient);
  apply();
}

void AppContext::setBackgroundGradient(const std::string& id) {
  // Refuse to persist a theme this account hasn't earned.
  if (achievementsLoaded && !isGradientUnlocked(getGradient(id), unlockedAchievementIds)) return;
  settings_.backgroundGradient = id;
  changed();
}

void AppContext::setFont(FontChoice font) {
  settings_.font = font;
  changed();
}

void AppContext::setTextColor(std::optional<std::string> color) {
  settings_.textColor = std::move(color);
  changed();
}

void AppContext::setLanguage(std::optional<std::string> language) {
  settings_.language = std::move(language);
  changed();
}

const Gradient& AppContext::backgroundGradient() const {
  const Gradient& requested = getGradient(settings_.backgroundGradient);
  if (!achievementsLoaded || isGradientUnlocked(requested, unlockedAchievementIds)) return requested;
  return getGradient(kDefaultGradientId);
}

const std::string& AppContext::language() const { return language_; }

void AppContext::setUnlockedAchievements(std::set<std::string> ids) {
  unlockedAchievementIds = std::move(ids);
  achievementsLoaded = true;
  apply();
}

}  // namespace shiba::ui
