#include "shiba/ui/i18n.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <unordered_map>

#include <nlohmann/json.hpp>

namespace shiba::ui {
namespace {

using Catalogue = std::unordered_map<std::string, std::string>;  // flattened dotted keys

std::map<std::string, Catalogue> g_catalogues;
std::string g_language = "en";

void flatten(const nlohmann::json& node, const std::string& prefix, Catalogue& out) {
  for (auto it = node.begin(); it != node.end(); ++it) {
    const std::string key = prefix.empty() ? it.key() : prefix + "." + it.key();
    if (it->is_object())
      flatten(*it, key, out);
    else if (it->is_string())
      out[key] = it->get<std::string>();
  }
}

const std::string* lookup(const std::string& lang, std::string_view key) {
  auto c = g_catalogues.find(lang);
  if (c == g_catalogues.end()) return nullptr;
  auto it = c->second.find(std::string(key));
  return it == c->second.end() ? nullptr : &it->second;
}

}  // namespace

const std::vector<Language>& languages() {
  static const std::vector<Language> list = {
      {"en", "English", "English", "🇬🇧"},
      {"ja", "Japanese", "日本語", "🇯🇵"},
      {"zh", "Mandarin", "中文", "🇨🇳"},
      {"pt", "Portuguese", "Português", "🇵🇹"},
      {"es", "Spanish", "Español", "🇪🇸"},
  };
  return list;
}

bool isSupportedLanguage(std::string_view code) {
  for (const auto& l : languages())
    if (code == l.code) return true;
  return false;
}

bool initI18n(const std::string& assetsDir) {
  bool ok = true;
  for (const auto& l : languages()) {
    std::ifstream in(assetsDir + "/locales/" + l.code + ".json");
    if (!in) {
      ok = false;
      continue;
    }
    try {
      nlohmann::json j = nlohmann::json::parse(in);
      Catalogue cat;
      flatten(j, "", cat);
      g_catalogues[l.code] = std::move(cat);
    } catch (const std::exception&) {
      ok = false;
    }
  }
  return ok && g_catalogues.count("en") > 0;
}

std::string detectSystemLanguage() {
  int count = 0;
  SDL_Locale** locales = SDL_GetPreferredLocales(&count);
  std::string result = "en";
  if (locales != nullptr) {
    for (int i = 0; i < count && locales[i] != nullptr; ++i) {
      std::string primary = locales[i]->language ? locales[i]->language : "";
      std::transform(primary.begin(), primary.end(), primary.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (isSupportedLanguage(primary)) {
        result = primary;
        break;
      }
    }
    SDL_free(locales);
  }
  return result;
}

std::string resolveLanguage(const std::string* setting) {
  if (setting != nullptr && isSupportedLanguage(*setting)) return *setting;
  return detectSystemLanguage();
}

void setLanguage(const std::string& code) { g_language = isSupportedLanguage(code) ? code : "en"; }

const std::string& currentLanguage() { return g_language; }

const char* trc(std::string_view key) {
  // Fall back to English rather than rendering a raw key.
  if (const std::string* s = lookup(g_language, key)) return s->c_str();
  if (const std::string* s = lookup("en", key)) return s->c_str();
  static std::unordered_map<std::string, std::string> missing;
  auto [it, inserted] = missing.emplace(std::string(key), std::string(key));
  if (inserted) SDL_Log("[i18n] missing translation key: %s", it->first.c_str());
  return it->second.c_str();
}

std::string tr(std::string_view key, TrVars vars) {
  std::string tmpl = trc(key);
  if (vars.size() == 0) return tmpl;
  // template.replace(/\{(\w+)\}/g, ...): known names substituted, others kept.
  std::string out;
  out.reserve(tmpl.size());
  for (size_t i = 0; i < tmpl.size();) {
    if (tmpl[i] == '{') {
      size_t j = i + 1;
      while (j < tmpl.size() && (std::isalnum(static_cast<unsigned char>(tmpl[j])) || tmpl[j] == '_')) ++j;
      if (j < tmpl.size() && tmpl[j] == '}' && j > i + 1) {
        const std::string_view name(tmpl.data() + i + 1, j - i - 1);
        bool found = false;
        for (const auto& [k, v] : vars) {
          if (k == name) {
            out += v;
            found = true;
            break;
          }
        }
        if (found) {
          i = j + 1;
          continue;
        }
      }
    }
    out += tmpl[i++];
  }
  return out;
}

}  // namespace shiba::ui
