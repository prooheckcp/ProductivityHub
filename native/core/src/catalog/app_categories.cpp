#include "shiba/core/app_categories.hpp"

#include <unordered_map>

#include "infra/text_util.hpp"

namespace shiba::core {
namespace {

// Locally-known app -> category fallback, used when the OS doesn't expose a
// category (Windows has no equivalent to macOS's LSApplicationCategoryType for
// arbitrary installed programs) or when macOS metadata lookup misses.
const std::unordered_map<std::string, std::string>& knownAppCategories() {
  static const std::unordered_map<std::string, std::string> kMap = {
      {"visual studio code", "Developer Tools"},
      {"vscodium", "Developer Tools"},
      {"cursor", "Developer Tools"},
      {"code", "Developer Tools"},
      {"xcode", "Developer Tools"},
      {"android studio", "Developer Tools"},
      {"intellij idea", "Developer Tools"},
      {"pycharm", "Developer Tools"},
      {"webstorm", "Developer Tools"},
      {"clion", "Developer Tools"},
      {"datagrip", "Developer Tools"},
      {"rubymine", "Developer Tools"},
      {"sublime text", "Developer Tools"},
      {"vim", "Developer Tools"},
      {"neovim", "Developer Tools"},
      {"terminal", "Developer Tools"},
      {"iterm2", "Developer Tools"},
      {"iterm", "Developer Tools"},
      {"warp", "Developer Tools"},
      {"hyper", "Developer Tools"},
      {"windows terminal", "Developer Tools"},
      {"powershell", "Developer Tools"},
      {"cmd", "Developer Tools"},
      {"docker", "Developer Tools"},
      {"docker desktop", "Developer Tools"},
      {"postman", "Developer Tools"},
      {"insomnia", "Developer Tools"},
      {"tableplus", "Developer Tools"},
      {"sequel pro", "Developer Tools"},
      {"sequel ace", "Developer Tools"},
      {"dbeaver", "Developer Tools"},
      {"mongodb compass", "Developer Tools"},
      {"github desktop", "Developer Tools"},
      {"gitkraken", "Developer Tools"},
      {"fork", "Developer Tools"},
      {"sourcetree", "Developer Tools"},
      {"claude", "Developer Tools"},
      {"roblox studio", "Developer Tools"},
      {"robloxstudio", "Developer Tools"},
      {"unity", "Developer Tools"},
      {"unity hub", "Developer Tools"},
      {"unityhub", "Developer Tools"},
      {"unreal engine", "Developer Tools"},
      {"unrealeditor", "Developer Tools"},
      {"unreal editor", "Developer Tools"},
      {"godot", "Developer Tools"},
      {"godot engine", "Developer Tools"},
      {"karasu engine", "Developer Tools"},
      {"karasu", "Developer Tools"},
      {"sparkstation", "Developer Tools"},
      {"spark station", "Developer Tools"},
      {"gamemaker", "Developer Tools"},
      {"gamemaker studio", "Developer Tools"},
      {"gamemaker studio 2", "Developer Tools"},
      {"construct", "Developer Tools"},
      {"construct 3", "Developer Tools"},
      {"construct 2", "Developer Tools"},
      {"cryengine", "Developer Tools"},
      {"rpg maker mv", "Developer Tools"},
      {"rpg maker mz", "Developer Tools"},
      {"rpg maker", "Developer Tools"},
      {"visual studio", "Developer Tools"},
      {"devenv", "Developer Tools"},
      {"rider", "Developer Tools"},
      {"jetbrains rider", "Developer Tools"},
      {"eclipse", "Developer Tools"},
      {"netbeans", "Developer Tools"},
      {"atom", "Developer Tools"},
      {"notepad++", "Developer Tools"},
      {"notepad_plus_plus", "Developer Tools"},
      {"google chrome", "Web Browser"},
      {"chrome", "Web Browser"},
      {"google chrome canary", "Web Browser"},
      {"google chrome beta", "Web Browser"},
      {"google chrome dev", "Web Browser"},
      {"chromium", "Web Browser"},
      {"ungoogled chromium", "Web Browser"},
      {"thorium", "Web Browser"},
      {"safari", "Web Browser"},
      {"safari technology preview", "Web Browser"},
      {"webkit", "Web Browser"},
      {"orion", "Web Browser"},
      {"firefox", "Web Browser"},
      {"mozilla firefox", "Web Browser"},
      {"firefox developer edition", "Web Browser"},
      {"firefox nightly", "Web Browser"},
      {"firefox-bin", "Web Browser"},
      {"waterfox", "Web Browser"},
      {"librewolf", "Web Browser"},
      {"zen browser", "Web Browser"},
      {"zen", "Web Browser"},
      {"floorp", "Web Browser"},
      {"microsoft edge", "Web Browser"},
      {"msedge", "Web Browser"},
      {"microsoft edge beta", "Web Browser"},
      {"microsoft edge dev", "Web Browser"},
      {"microsoft edge canary", "Web Browser"},
      {"brave browser", "Web Browser"},
      {"brave", "Web Browser"},
      {"brave browser beta", "Web Browser"},
      {"brave browser nightly", "Web Browser"},
      {"arc", "Web Browser"},
      {"opera", "Web Browser"},
      {"opera gx", "Web Browser"},
      {"opera beta", "Web Browser"},
      {"opera developer", "Web Browser"},
      {"vivaldi", "Web Browser"},
      {"tor browser", "Web Browser"},
      {"tor", "Web Browser"},
      {"duckduckgo", "Web Browser"},
      {"duckduckgo privacy browser", "Web Browser"},
      {"yandex", "Web Browser"},
      {"yandex browser", "Web Browser"},
      {"maxthon", "Web Browser"},
      {"sigmaos", "Web Browser"},
      {"min", "Web Browser"},
      {"internet explorer", "Web Browser"},
      {"iexplore", "Web Browser"},
      {"samsung internet", "Web Browser"},
      {"epiphany", "Web Browser"},
      {"gnome web", "Web Browser"},
      {"slack", "Communication"},
      {"discord", "Communication"},
      {"microsoft teams", "Communication"},
      {"teams", "Communication"},
      {"zoom", "Communication"},
      {"zoom.us", "Communication"},
      {"messages", "Communication"},
      {"mail", "Communication"},
      {"outlook", "Communication"},
      {"telegram", "Communication"},
      {"whatsapp", "Communication"},
      {"skype", "Communication"},
      {"figma", "Design"},
      {"sketch", "Design"},
      {"adobe photoshop", "Design"},
      {"photoshop", "Design"},
      {"adobe illustrator", "Design"},
      {"illustrator", "Design"},
      {"affinity designer", "Design"},
      {"affinity photo", "Design"},
      {"notion", "Productivity"},
      {"obsidian", "Productivity"},
      {"evernote", "Productivity"},
      {"anki", "Productivity"},
      {"microsoft word", "Productivity"},
      {"winword", "Productivity"},
      {"microsoft excel", "Productivity"},
      {"excel", "Productivity"},
      {"microsoft powerpoint", "Productivity"},
      {"powerpnt", "Productivity"},
      {"pages", "Productivity"},
      {"numbers", "Productivity"},
      {"keynote", "Productivity"},
      {"spotify", "Entertainment"},
      {"apple music", "Entertainment"},
      {"music", "Entertainment"},
      {"netflix", "Entertainment"},
      {"vlc", "Entertainment"},
      {"steam", "Games"},
      {"epic games launcher", "Games"},
      {"epic games", "Games"},
      {"battle.net", "Games"},
      {"riot client", "Games"},
      {"ea", "Games"},
      {"ea app", "Games"},
      {"origin", "Games"},
      {"gog galaxy", "Games"},
      {"ubisoft connect", "Games"},
      {"uplay", "Games"},
      {"finder", "Utilities"},
      {"explorer", "Utilities"},
      {"activity monitor", "Utilities"},
      {"task manager", "Utilities"},
      {"system preferences", "Utilities"},
      {"system settings", "Utilities"},  };
  return kMap;
}

std::string normalise(std::string_view appName) { return text::asciiLower(text::jsTrim(appName)); }

}  // namespace

const char* toString(AppLeaderboardCategory c) { return c == AppLeaderboardCategory::Games ? "games" : "devtools"; }

const std::vector<CatalogItem>& devToolsCatalog() {
  static const std::vector<CatalogItem> kItems = {
      {"VS Code", {"visual studio code", "vscode", "vscodium", "code", "code - insiders"}},
      {"Cursor", {"cursor"}},
      {"Visual Studio", {"visual studio", "devenv"}},
      {"IntelliJ IDEA", {"intellij idea", "intellij"}},
      {"PyCharm", {"pycharm"}},
      {"WebStorm", {"webstorm"}},
      {"Rider", {"jetbrains rider", "rider"}},
      {"CLion", {"clion"}},
      {"Android Studio", {"android studio"}},
      {"Xcode", {"xcode"}},
      {"Sublime Text", {"sublime text", "sublime"}},
      {"Neovim", {"neovim", "nvim"}},
      {"Notepad++", {"notepad++", "notepad_plus_plus"}},
      {"Eclipse", {"eclipse"}},
      {"Unity", {"unity hub", "unityhub", "unity"}},
      {"Unreal Engine", {"unreal engine", "unrealeditor", "unreal editor"}},
      {"Godot", {"godot engine", "godot"}},
      {"Roblox Studio", {"roblox studio", "robloxstudio"}},
      {"GameMaker", {"gamemaker studio", "gamemaker"}},
      {"Karasu Engine", {"karasu engine", "karasu"}},
      {"Blender", {"blender"}},
      {"Docker", {"docker desktop", "docker"}},
      {"Postman", {"postman"}},
      {"Figma", {"figma"}},
      {"GitHub Desktop", {"github desktop"}},
      {"SparkStation", {"sparkstation", "spark station"}},
      {"Terminal", {"iterm2", "iterm", "warp", "windows terminal", "terminal"}},  };
  return kItems;
}

const std::vector<CatalogItem>& gamesCatalog() {
  static const std::vector<CatalogItem> kItems = {
      {"League of Legends", {"league of legends", "leagueclient", "league"}},
      {"Valorant", {"valorant"}},
      {"Counter-Strike 2", {"counter-strike 2", "counter-strike", "cs2", "csgo"}},
      {"Minecraft", {"minecraft"}},
      {"Fortnite", {"fortnite"}},
      {"Dota 2", {"dota 2", "dota2"}},
      {"Overwatch 2", {"overwatch 2", "overwatch"}},
      {"Roblox", {"roblox"}},
      {"Genshin Impact", {"genshin impact", "genshin"}},
      {"Apex Legends", {"apex legends"}},
      {"Grand Theft Auto V", {"grand theft auto v", "grand theft auto", "gta v", "gtav", "gta5"}},
      {"Call of Duty", {"call of duty", "modern warfare", "warzone"}},
      {"World of Warcraft", {"world of warcraft"}},
      {"Elden Ring", {"elden ring"}},
      {"The Sims 4", {"the sims 4", "the sims"}},
      {"Rocket League", {"rocket league"}},
      {"Among Us", {"among us"}},
      {"Steam", {"steam"}},  };
  return kItems;
}

namespace {

// Exact-alias lookup (fast path); first writer wins, dev tools before games.
const std::unordered_map<std::string, CatalogMatch>& exactAliases() {
  static const std::unordered_map<std::string, CatalogMatch> kMap = [] {
    std::unordered_map<std::string, CatalogMatch> m;
    for (const auto& t : devToolsCatalog())
      for (const auto& a : t.aliases) m.emplace(a, CatalogMatch{AppLeaderboardCategory::Devtools, t.name});
    for (const auto& g : gamesCatalog())
      for (const auto& a : g.aliases) m.emplace(a, CatalogMatch{AppLeaderboardCategory::Games, g.name});
    return m;
  }();
  return kMap;
}

}  // namespace

std::optional<CatalogMatch> matchAppToItem(std::string_view appName) {
  const std::string name = normalise(appName);
  if (name.empty()) return std::nullopt;
  const auto& exact = exactAliases();
  if (auto it = exact.find(name); it != exact.end()) return it->second;
  // Substring fallback, but only for reasonably long aliases to avoid short false
  // positives (e.g. "code" inside "xcode"). Dev tools first.
  for (const auto& t : devToolsCatalog())
    for (const auto& a : t.aliases)
      if (a.size() >= 5 && name.find(a) != std::string::npos) return CatalogMatch{AppLeaderboardCategory::Devtools, t.name};
  for (const auto& g : gamesCatalog())
    for (const auto& a : g.aliases)
      if (a.size() >= 5 && name.find(a) != std::string::npos) return CatalogMatch{AppLeaderboardCategory::Games, g.name};
  return std::nullopt;
}

std::optional<AppLeaderboardCategory> categoryForItem(std::string_view item) {
  // ITEM_CATEGORY is filled devtools first, then games; a later set() wins.
  std::optional<AppLeaderboardCategory> out;
  for (const auto& t : devToolsCatalog())
    if (t.name == item) out = AppLeaderboardCategory::Devtools;
  for (const auto& g : gamesCatalog())
    if (g.name == item) out = AppLeaderboardCategory::Games;
  return out;
}

std::optional<std::string> lookupExplicitCategory(std::string_view appName) {
  if (appName.empty()) return std::nullopt;
  const auto& map = knownAppCategories();
  auto it = map.find(normalise(appName));
  if (it == map.end()) return std::nullopt;
  return it->second;
}

std::optional<std::string> lookupKnownCategory(std::string_view appName) {
  if (appName.empty()) return std::nullopt;
  if (auto explicitCategory = lookupExplicitCategory(appName)) return explicitCategory;
  // Fall back to the curated games catalog (League, Valorant, Minecraft, ...) so
  // popular titles are categorized as Games without duplicating the list here.
  auto match = matchAppToItem(appName);
  if (match && match->category == AppLeaderboardCategory::Games) return std::string("Games");
  return std::nullopt;
}

bool isDevToolsApp(std::string_view appName) { return lookupKnownCategory(appName) == std::optional<std::string>("Developer Tools"); }

bool isGameApp(std::string_view appName) { return lookupKnownCategory(appName) == std::optional<std::string>("Games"); }

}  // namespace shiba::core
