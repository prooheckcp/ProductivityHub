#include "shiba/core/logic/catalogs.hpp"

#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <random>
#include <unordered_map>
#include <unordered_set>

#include "logic/js_compat.hpp"

namespace shiba::core {

// ---- countries.ts --------------------------------------------------------------

const std::vector<Country>& countries() {
  static const std::vector<Country> kList = {
      {"AR", "Argentina"},     {"AU", "Australia"},
      {"AT", "Austria"},       {"BE", "Belgium"},
      {"BR", "Brazil"},        {"BG", "Bulgaria"},
      {"CA", "Canada"},        {"CL", "Chile"},
      {"CN", "China"},         {"CO", "Colombia"},
      {"HR", "Croatia"},       {"CZ", "Czechia"},
      {"DK", "Denmark"},       {"EG", "Egypt"},
      {"EE", "Estonia"},       {"FI", "Finland"},
      {"FR", "France"},        {"DE", "Germany"},
      {"GR", "Greece"},        {"HK", "Hong Kong"},
      {"HU", "Hungary"},       {"IN", "India"},
      {"ID", "Indonesia"},     {"IE", "Ireland"},
      {"IL", "Israel"},        {"IT", "Italy"},
      {"JP", "Japan"},         {"KR", "South Korea"},
      {"LV", "Latvia"},        {"LT", "Lithuania"},
      {"MY", "Malaysia"},      {"MX", "Mexico"},
      {"NL", "Netherlands"},   {"NZ", "New Zealand"},
      {"NG", "Nigeria"},       {"NO", "Norway"},
      {"PK", "Pakistan"},      {"PE", "Peru"},
      {"PH", "Philippines"},   {"PL", "Poland"},
      {"PT", "Portugal"},      {"RO", "Romania"},
      {"RU", "Russia"},        {"SA", "Saudi Arabia"},
      {"RS", "Serbia"},        {"SG", "Singapore"},
      {"SK", "Slovakia"},      {"SI", "Slovenia"},
      {"ZA", "South Africa"},  {"ES", "Spain"},
      {"SE", "Sweden"},        {"CH", "Switzerland"},
      {"TW", "Taiwan"},        {"TH", "Thailand"},
      {"TR", "T\xC3\xBCrkiye"}, {"UA", "Ukraine"},
      {"AE", "United Arab Emirates"}, {"GB", "United Kingdom"},
      {"US", "United States"}, {"UY", "Uruguay"},
      {"VN", "Vietnam"},
  };
  return kList;
}

namespace {

const Country* findCountry(const std::string& code) {
  for (const Country& c : countries()) {
    if (code == c.code) return &c;
  }
  return nullptr;
}

}  // namespace

std::string countryName(const std::optional<std::string>& code) {
  if (!code || code->empty()) return "Unknown";
  const Country* c = findCountry(*code);
  return c ? c->name : *code;
}

std::string countryFlag(const std::optional<std::string>& code) {
  if (!code || code->size() != 2) return "\xF0\x9F\x8F\xB3\xEF\xB8\x8F";  // white flag + VS16
  const uint32_t base = 0x1f1e6;
  const std::string cc = js::asciiUpper(*code);
  std::string out;
  js::appendUtf8(out, base + static_cast<uint32_t>(static_cast<unsigned char>(cc[0]) - 65));
  js::appendUtf8(out, base + static_cast<uint32_t>(static_cast<unsigned char>(cc[1]) - 65));
  return out;
}

std::optional<std::string> countryFromLocaleTag(const std::string& tag) {
  // Mirrors `new Intl.Locale(tag).region`: language, optional script, optional
  // region. A malformed tag makes Intl.Locale throw, which the TS catches.
  std::vector<std::string> parts;
  std::string cur;
  for (char ch : tag) {
    if (ch == '-') {
      parts.push_back(cur);
      cur.clear();
    } else {
      cur += ch;
    }
  }
  parts.push_back(cur);
  auto allAlpha = [](const std::string& s) {
    for (char ch : s) {
      if (!std::isalpha(static_cast<unsigned char>(ch))) return false;
    }
    return !s.empty();
  };
  auto allDigit = [](const std::string& s) {
    for (char ch : s) {
      if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
    }
    return !s.empty();
  };
  if (parts.empty()) return std::nullopt;
  const std::string& lang = parts[0];
  if (!allAlpha(lang) || lang.size() < 2 || lang.size() > 8 || lang.size() == 4) return std::nullopt;
  size_t i = 1;
  if (i < parts.size() && parts[i].size() == 4 && allAlpha(parts[i])) ++i;
  std::optional<std::string> region;
  if (i < parts.size()) {
    if ((parts[i].size() == 2 && allAlpha(parts[i])) || (parts[i].size() == 3 && allDigit(parts[i]))) {
      region = js::asciiUpper(parts[i]);
    }
  }
  for (const std::string& p : parts) {
    if (p.empty()) return std::nullopt;
    for (char ch : p) {
      if (!std::isalnum(static_cast<unsigned char>(ch))) return std::nullopt;
    }
  }
  if (region && findCountry(*region)) return region;
  return std::nullopt;
}

// ---- languageExtensions.ts -----------------------------------------------------

const std::vector<std::pair<const char*, const char*>>& extensionLanguageMap() {
  static const std::vector<std::pair<const char*, const char*>> kMap = {
      {"ts", "TypeScript"},     {"mts", "TypeScript"},   {"cts", "TypeScript"},  {"tsx", "TypeScript"},
      {"js", "JavaScript"},     {"mjs", "JavaScript"},   {"cjs", "JavaScript"},  {"jsx", "JavaScript"},
      {"py", "Python"},         {"pyw", "Python"},       {"pyi", "Python"},      {"java", "Java"},
      {"c", "C"},               {"h", "C"},              {"cpp", "C++"},         {"cc", "C++"},
      {"cxx", "C++"},           {"hpp", "C++"},          {"hh", "C++"},          {"hxx", "C++"},
      {"cs", "C#"},             {"go", "Go"},            {"rs", "Rust"},         {"rb", "Ruby"},
      {"erb", "Ruby"},          {"php", "PHP"},          {"swift", "Swift"},     {"kt", "Kotlin"},
      {"kts", "Kotlin"},        {"dart", "Dart"},        {"html", "HTML"},       {"htm", "HTML"},
      {"css", "CSS"},           {"scss", "SCSS"},        {"sass", "Sass"},       {"less", "Less"},
      {"json", "JSON"},         {"jsonc", "JSON"},       {"yaml", "YAML"},       {"yml", "YAML"},
      {"md", "Markdown"},       {"markdown", "Markdown"}, {"sh", "Shell"},       {"bash", "Shell"},
      {"zsh", "Shell"},         {"sql", "SQL"},          {"vue", "Vue"},         {"xml", "XML"},
      {"lua", "Lua"},           {"luau", "Luau"},        {"pl", "Perl"},         {"pm", "Perl"},
      {"r", "R"},               {"scala", "Scala"},      {"sc", "Scala"},        {"hs", "Haskell"},
      {"ex", "Elixir"},         {"exs", "Elixir"},       {"clj", "Clojure"},     {"cljc", "Clojure"},
      {"cljs", "ClojureScript"}, {"ps1", "PowerShell"},  {"psm1", "PowerShell"}, {"m", "Objective-C"},
      {"mm", "Objective-C++"},
      // `extensionOf` returns the sentinel 'dockerfile' for a file literally named
      // `Dockerfile`; without this entry 'Dockerfile' would be missing from the
      // tracked set and its time filtered out of every stat.
      {"dockerfile", "Dockerfile"},
      {"toml", "TOML"},         {"ini", "INI"},          {"bat", "Batch"},       {"cmd", "Batch"},
      {"gradle", "Gradle"},     {"groovy", "Groovy"},    {"vb", "Visual Basic"}, {"fs", "F#"},
      {"fsx", "F#"},            {"elm", "Elm"},          {"erl", "Erlang"},      {"hrl", "Erlang"},
      {"jl", "Julia"},          {"nim", "Nim"},          {"zig", "Zig"},         {"proto", "Protocol Buffers"},
      {"graphql", "GraphQL"},   {"gql", "GraphQL"},      {"tf", "Terraform"},    {"svelte", "Svelte"},
      {"astro", "Astro"},
  };
  return kMap;
}

namespace {

const std::unordered_map<std::string, std::string>& extensionIndex() {
  static const std::unordered_map<std::string, std::string> kIndex = [] {
    std::unordered_map<std::string, std::string> m;
    for (const auto& [ext, lang] : extensionLanguageMap()) m.emplace(ext, lang);
    return m;
  }();
  return kIndex;
}

const std::unordered_set<std::string>& trackedLanguages() {
  static const std::unordered_set<std::string> kSet = [] {
    std::unordered_set<std::string> s;
    for (const auto& [ext, lang] : extensionLanguageMap()) s.insert(lang);
    return s;
  }();
  return kSet;
}

std::string extensionOf(const std::string& fileName) {
  const size_t slash = fileName.find_last_of("\\/");
  const std::string base = slash == std::string::npos ? fileName : fileName.substr(slash + 1);
  if (js::asciiLower(base) == "dockerfile") return "dockerfile";
  const size_t dot = base.rfind('.');
  if (dot == std::string::npos || dot == 0) return "";
  return js::asciiLower(base.substr(dot + 1));
}

std::string titleCase(const std::string& value) {
  if (value.empty()) return "Other";
  std::string out = value;
  out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
  return out;
}

}  // namespace

bool isTrackedLanguage(std::string_view language) { return trackedLanguages().count(std::string(language)) > 0; }

std::string languageForFile(const std::string& fileName, const std::optional<std::string>& fallbackLanguageId) {
  const std::string ext = extensionOf(fileName);
  if (ext == "dockerfile") return "Dockerfile";
  const auto it = extensionIndex().find(ext);
  if (it != extensionIndex().end()) return it->second;
  if (fallbackLanguageId && !fallbackLanguageId->empty()) return titleCase(*fallbackLanguageId);
  return "Other";
}

// ---- languages.ts --------------------------------------------------------------

const std::vector<UiLanguage>& uiLanguages() {
  static const std::vector<UiLanguage> kList = {
      {"en", "English", "English", "\xF0\x9F\x87\xAC\xF0\x9F\x87\xA7"},
      {"ja", "Japanese", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", "\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5"},
      {"zh", "Mandarin", "\xE4\xB8\xAD\xE6\x96\x87", "\xF0\x9F\x87\xA8\xF0\x9F\x87\xB3"},
      {"pt", "Portuguese", "Portugu\xC3\xAAs", "\xF0\x9F\x87\xB5\xF0\x9F\x87\xB9"},
      {"es", "Spanish", "Espa\xC3\xB1ol", "\xF0\x9F\x87\xAA\xF0\x9F\x87\xB8"},
  };
  return kList;
}

bool isSupportedLanguage(const std::optional<std::string>& value) {
  if (!value || value->empty()) return false;
  for (const UiLanguage& l : uiLanguages()) {
    if (*value == l.code) return true;
  }
  return false;
}

std::string detectSystemLanguage(const std::vector<std::string>& localeTags) {
  for (const std::string& tag : localeTags) {
    if (tag.empty()) continue;
    const std::string lower = js::asciiLower(tag);
    const std::string primary = lower.substr(0, lower.find_first_of("-_"));
    if (isSupportedLanguage(primary)) return primary;
  }
  return kDefaultLanguage;
}

std::string resolveLanguage(const std::optional<std::string>& setting, const std::vector<std::string>& localeTags) {
  if (isSupportedLanguage(setting)) return *setting;
  return detectSystemLanguage(localeTags);
}

// ---- usernames.ts --------------------------------------------------------------

namespace {
const char* const kAdjectives[] = {"Swift", "Brave",  "Cosmic", "Turbo",  "Mighty", "Sneaky", "Lucky",
                                   "Clever", "Fuzzy", "Neon",   "Pixel",  "Rapid",  "Silent", "Golden",
                                   "Wild",  "Sunny",  "Frosty", "Zesty",  "Nimble", "Bold"};
const char* const kNouns[] = {"Shiba", "Coder",   "Ninja", "Panda",   "Falcon", "Otter", "Dragon",
                              "Fox",   "Wolf",    "Byte",  "Tiger",   "Comet",  "Raccoon", "Hawk",
                              "Yeti",  "Koala",   "Phoenix", "Lynx",  "Badger", "Puffin"};
}  // namespace

std::string randomUsername(const std::function<double()>& random) {
  const auto a = kAdjectives[static_cast<int>(std::floor(random() * 20))];
  const auto n = kNouns[static_cast<int>(std::floor(random() * 20))];
  const int num = static_cast<int>(std::floor(random() * 9000)) + 1000;
  return std::string(a) + n + std::to_string(num);
}

std::string randomUsername() {
  static thread_local std::mt19937_64 rng{std::random_device{}()};
  std::uniform_real_distribution<double> dist(0.0, 1.0);
  return randomUsername([&] { return dist(rng); });
}

// ---- calendarColors.ts ---------------------------------------------------------

const std::vector<CalendarColor>& calendarColors() {
  static const std::vector<CalendarColor> kList = {
      {"indigo", "Indigo", "#6366f1"}, {"violet", "Violet", "#8b5cf6"}, {"blue", "Blue", "#0ea5e9"},
      {"teal", "Teal", "#14b8a6"},     {"green", "Green", "#16a34a"},   {"lime", "Lime", "#65a30d"},
      {"amber", "Amber", "#f59e0b"},   {"orange", "Orange", "#f97316"}, {"red", "Red", "#e5484d"},
      {"pink", "Pink", "#ec4899"},     {"slate", "Slate", "#64748b"},
  };
  return kList;
}

namespace {

const CalendarColor* findColor(const std::string& key) {
  for (const CalendarColor& c : calendarColors()) {
    if (key == c.key) return &c;
  }
  return nullptr;
}

std::optional<std::array<int, 3>> parseHex(const std::string& hexIn) {
  std::string hex = js::trim(hexIn);
  if (!hex.empty() && hex[0] == '#') hex = hex.substr(1);
  if (hex.size() != 6) return std::nullopt;
  for (char ch : hex) {
    if (!std::isxdigit(static_cast<unsigned char>(ch))) return std::nullopt;
  }
  const long value = std::stol(hex, nullptr, 16);
  return std::array<int, 3>{static_cast<int>((value >> 16) & 255), static_cast<int>((value >> 8) & 255),
                            static_cast<int>(value & 255)};
}

}  // namespace

std::string calendarColorHex(const std::optional<std::string>& key) {
  if (key && !key->empty()) {
    if (const CalendarColor* c = findColor(*key)) return c->hex;
  }
  return findColor(kDefaultCalendarColor)->hex;
}

std::string nearestCalendarColor(const std::optional<std::string>& hex) {
  const auto target = (hex && !hex->empty()) ? parseHex(*hex) : std::nullopt;
  if (!target) return kDefaultCalendarColor;
  std::string best = kDefaultCalendarColor;
  long bestDistance = LONG_MAX;
  for (const CalendarColor& c : calendarColors()) {
    const auto candidate = parseHex(c.hex);
    if (!candidate) continue;
    const long d0 = (*candidate)[0] - (*target)[0];
    const long d1 = (*candidate)[1] - (*target)[1];
    const long d2 = (*candidate)[2] - (*target)[2];
    const long distance = d0 * d0 + d1 * d1 + d2 * d2;
    if (distance < bestDistance) {
      bestDistance = distance;
      best = c.key;
    }
  }
  return best;
}

std::optional<std::string> googleEventColor(const std::optional<std::string>& colorId) {
  static const std::unordered_map<std::string, std::string> kGoogleEventColorHex = {
      {"1", "#7986cb"}, {"2", "#33b679"}, {"3", "#8e24aa"},  {"4", "#e67c73"},
      {"5", "#f6c026"}, {"6", "#f5511d"}, {"7", "#039be5"},  {"8", "#616161"},
      {"9", "#3f51b5"}, {"10", "#0b8043"}, {"11", "#d60000"},
  };
  if (!colorId || colorId->empty()) return std::nullopt;
  const auto it = kGoogleEventColorHex.find(*colorId);
  if (it == kGoogleEventColorHex.end()) return std::nullopt;
  return nearestCalendarColor(it->second);
}

}  // namespace shiba::core
