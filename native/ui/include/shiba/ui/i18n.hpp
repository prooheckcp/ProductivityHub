// Translations: a port of i18n/I18nContext.tsx over the locale catalogues in
// native/assets/locales/<code>.json (generated from i18n/locales/*.ts).
#pragma once

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace shiba::ui {

// shared/languages.ts LANGUAGES.
struct Language {
  const char* code;        // 'en' 'ja' 'zh' 'pt' 'es'
  const char* name;        // English name
  const char* nativeName;  // what the picker shows
  const char* flag;        // emoji
};
const std::vector<Language>& languages();
bool isSupportedLanguage(std::string_view code);

// Loads every catalogue from <assetsDir>/locales.
bool initI18n(const std::string& assetsDir);

// detectSystemLanguage(): the first OS preferred locale we ship (primary subtag
// only, every zh variant -> zh), else 'en'.
std::string detectSystemLanguage();
// resolveLanguage(): an explicit supported setting wins, else the system's.
std::string resolveLanguage(const std::string* setting);

// The language being rendered.
void setLanguage(const std::string& code);
const std::string& currentLanguage();

// t(key, vars): dotted key lookup in the current catalogue, falling back to
// English, then to the key itself. `{name}` placeholders are replaced from vars;
// unknown placeholders stay as written.
using TrVars = std::initializer_list<std::pair<std::string_view, std::string>>;
std::string tr(std::string_view key, TrVars vars = {});
// The same, returning a pointer that stays valid until the language changes
// (no allocation; handy for ImGui labels). No interpolation.
const char* trc(std::string_view key);

}  // namespace shiba::ui
