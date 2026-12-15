#include "common/platform_detail.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace shiba::platform::detail {

namespace {

std::string envOr(const char* name) {
  const char* v = std::getenv(name);
  return v ? std::string(v) : std::string();
}

fs::path homeDir() {
  std::string home = envOr("HOME");
  if (home.empty()) home = envOr("USERPROFILE");
  return home.empty() ? fs::path(".") : fs::path(home);
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

std::vector<std::string_view> splitLines(std::string_view content) {
  std::vector<std::string_view> lines;
  size_t start = 0;
  while (start <= content.size()) {
    size_t nl = content.find('\n', start);
    if (nl == std::string_view::npos) {
      if (start < content.size()) lines.push_back(content.substr(start));
      break;
    }
    lines.push_back(content.substr(start, nl - start));
    start = nl + 1;
  }
  return lines;
}

bool equalsNoCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
      return false;
  }
  return true;
}

}  // namespace

std::string stripDotApp(std::string_view name) {
  if (endsWithNoCase(name, ".app")) name.remove_suffix(4);
  return std::string(name);
}

std::string stripTrailingSlash(std::string_view path) {
  while (path.size() > 1 && path.back() == '/') path.remove_suffix(1);
  return std::string(path);
}

bool endsWithNoCase(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && equalsNoCase(s.substr(s.size() - suffix.size()), suffix);
}

std::string encodeArgs(const std::vector<std::string>& args) {
  std::string out;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i) out.push_back('\0');
    out += args[i];
  }
  return out;
}

std::vector<std::string> decodeArgs(std::string_view data) {
  std::vector<std::string> out;
  if (data.empty()) return out;
  size_t start = 0;
  while (true) {
    size_t z = data.find('\0', start);
    if (z == std::string_view::npos) {
      out.emplace_back(data.substr(start));
      break;
    }
    out.emplace_back(data.substr(start, z - start));
    start = z + 1;
  }
  return out;
}

std::string windowsQuoteArg(std::string_view arg) {
  // Rules of CommandLineToArgvW: backslashes are literal unless they precede a
  // quote; 2n backslashes + quote -> n backslashes and a delimiter.
  if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string_view::npos) return std::string(arg);
  std::string out = "\"";
  size_t backslashes = 0;
  for (char c : arg) {
    if (c == '\\') {
      ++backslashes;
    } else if (c == '"') {
      out.append(backslashes * 2 + 1, '\\');
      out.push_back('"');
      backslashes = 0;
    } else {
      out.append(backslashes, '\\');
      out.push_back(c);
      backslashes = 0;
    }
  }
  out.append(backslashes * 2, '\\');
  out.push_back('"');
  return out;
}

std::string windowsRunCommand(std::string_view exePath) {
  // Always quoted, as Electron writes it.
  return "\"" + std::string(exePath) + "\" --hidden";
}

std::string windowsUrlOpenCommand(std::string_view exePath) {
  return "\"" + std::string(exePath) + "\" \"%1\"";
}

fs::path xdgConfigHome() {
  std::string v = envOr("XDG_CONFIG_HOME");
  if (!v.empty() && fs::path(v).is_absolute()) return v;
  return homeDir() / ".config";
}

fs::path xdgDataHome() {
  std::string v = envOr("XDG_DATA_HOME");
  if (!v.empty() && fs::path(v).is_absolute()) return v;
  return homeDir() / ".local" / "share";
}

std::vector<fs::path> xdgDataDirs() {
  std::vector<fs::path> dirs{xdgDataHome()};
  std::string v = envOr("XDG_DATA_DIRS");
  if (v.empty()) v = "/usr/local/share:/usr/share";
  size_t start = 0;
  while (start <= v.size()) {
    size_t colon = v.find(':', start);
    std::string part = v.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
    if (!part.empty()) dirs.emplace_back(part);
    if (colon == std::string::npos) break;
    start = colon + 1;
  }
  return dirs;
}

fs::path xdgRuntimeDir() {
  std::string v = envOr("XDG_RUNTIME_DIR");
  if (!v.empty()) return v;
  std::error_code ec;
  fs::path tmp = fs::temp_directory_path(ec);
  return ec ? fs::path("/tmp") : tmp;
}

std::string desktopExecArg(std::string_view arg) {
  // Spec: arguments with reserved characters are double-quoted; inside quotes
  // `"`, `` ` ``, `$` and `\` are escaped with a backslash. The Exec value is
  // then a string value, whose own escaping doubles every backslash.
  bool needsQuotes = arg.empty() ||
                     arg.find_first_of(" \t\n\"'\\><~|&;$*?#()`") != std::string_view::npos;
  std::string quoted;
  if (!needsQuotes) {
    quoted = std::string(arg);
  } else {
    quoted = "\"";
    for (char c : arg) {
      if (c == '"' || c == '`' || c == '$' || c == '\\') quoted.push_back('\\');
      quoted.push_back(c);
    }
    quoted.push_back('"');
  }
  std::string out;
  for (char c : quoted) {
    if (c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  // A literal percent must be doubled in Exec.
  std::string final;
  for (char c : out) {
    if (c == '%') final.push_back('%');
    final.push_back(c);
  }
  return final;
}

std::string autostartDesktopEntry(std::string_view exePath) {
  std::ostringstream s;
  s << "[Desktop Entry]\n"
    << "Type=Application\n"
    << "Name=Shiba Track\n"
    << "Exec=" << desktopExecArg(exePath) << " --hidden\n"
    << "Terminal=false\n"
    << "NoDisplay=false\n"
    << "Hidden=false\n"
    << "X-GNOME-Autostart-enabled=true\n";
  return s.str();
}

std::string urlHandlerDesktopEntry(std::string_view exePath) {
  std::ostringstream s;
  s << "[Desktop Entry]\n"
    << "Type=Application\n"
    << "Name=Shiba Track\n"
    << "Exec=" << desktopExecArg(exePath) << " %u\n"
    << "Terminal=false\n"
    << "NoDisplay=true\n"
    << "MimeType=x-scheme-handler/shibatrack;\n";
  return s.str();
}

bool autostartContentEnabled(std::string_view content) {
  auto hidden = desktopEntryValue(content, "Hidden");
  if (hidden && equalsNoCase(*hidden, "true")) return false;
  auto gnome = desktopEntryValue(content, "X-GNOME-Autostart-enabled");
  if (gnome && equalsNoCase(*gnome, "false")) return false;
  return true;
}

bool writeFileAtomic(const fs::path& path, std::string_view content) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  fs::path tmp = path;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) return false;
  }
  fs::rename(tmp, path, ec);
  if (ec) {
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

std::optional<std::string> readFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string setMimeDefault(std::string_view content, std::string_view mime, std::string_view desktopId) {
  const std::string_view group = "[Default Applications]";
  std::vector<std::string_view> lines = splitLines(content);
  std::string entry = std::string(mime) + "=" + std::string(desktopId) + ";";
  std::vector<std::string> out;
  bool inGroup = false, groupSeen = false, written = false;
  for (std::string_view raw : lines) {
    std::string_view line = trim(raw);
    if (!line.empty() && line.front() == '[') {
      if (inGroup && !written) {
        out.push_back(entry);
        written = true;
      }
      inGroup = line == group;
      if (inGroup) groupSeen = true;
      out.emplace_back(raw);
      continue;
    }
    if (inGroup) {
      size_t eq = line.find('=');
      if (eq != std::string_view::npos && trim(line.substr(0, eq)) == mime) {
        if (!written) {
          out.push_back(entry);
          written = true;
        }
        continue;
      }
    }
    out.emplace_back(raw);
  }
  if (inGroup && !written) {
    out.push_back(entry);
    written = true;
  }
  if (!groupSeen) {
    if (!out.empty() && !out.back().empty()) out.emplace_back("");
    out.emplace_back(group);
    out.push_back(entry);
  }
  std::string result;
  for (const auto& l : out) {
    result += l;
    result += '\n';
  }
  return result;
}

bool setAutostartFile(const fs::path& configHome, std::string_view exePath, bool enabled) {
  const fs::path file = configHome / "autostart" / kAutostartFileName;
  if (enabled) return writeFileAtomic(file, autostartDesktopEntry(exePath));
  std::error_code ec;
  fs::remove(file, ec);
  return !fs::exists(file, ec);
}

bool autostartFileEnabled(const fs::path& configHome) {
  auto content = readFile(configHome / "autostart" / kAutostartFileName);
  return content && autostartContentEnabled(*content);
}

bool writeUrlHandlerFiles(const fs::path& dataHome, const fs::path& configHome, std::string_view exePath) {
  if (!writeFileAtomic(dataHome / "applications" / kUrlHandlerDesktopId, urlHandlerDesktopEntry(exePath)))
    return false;
  const fs::path mimeapps = configHome / "mimeapps.list";
  std::string current = readFile(mimeapps).value_or("");
  return writeFileAtomic(mimeapps, setMimeDefault(current, "x-scheme-handler/shibatrack", kUrlHandlerDesktopId));
}

std::optional<std::string> desktopEntryValue(std::string_view content, std::string_view key) {
  bool inEntry = false;
  for (std::string_view raw : splitLines(content)) {
    std::string_view line = trim(raw);
    if (line.empty() || line.front() == '#') continue;
    if (line.front() == '[') {
      inEntry = line == "[Desktop Entry]";
      continue;
    }
    if (!inEntry) continue;
    size_t eq = line.find('=');
    if (eq == std::string_view::npos) continue;
    if (trim(line.substr(0, eq)) == key) return std::string(trim(line.substr(eq + 1)));
  }
  return std::nullopt;
}

std::string execProgram(std::string_view exec) {
  exec = trim(exec);
  std::string out;
  if (!exec.empty() && exec.front() == '"') {
    for (size_t i = 1; i < exec.size(); ++i) {
      char c = exec[i];
      if (c == '\\' && i + 1 < exec.size()) {
        out.push_back(exec[++i]);
      } else if (c == '"') {
        break;
      } else {
        out.push_back(c);
      }
    }
    return out;
  }
  size_t sp = exec.find_first_of(" \t");
  return std::string(exec.substr(0, sp));
}

namespace {

std::string baseName(std::string_view p) {
  size_t slash = p.find_last_of('/');
  return std::string(slash == std::string_view::npos ? p : p.substr(slash + 1));
}

bool isPng(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  unsigned char sig[8] = {};
  in.read(reinterpret_cast<char*>(sig), 8);
  static const unsigned char kSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  return in.gcount() == 8 && std::equal(sig, sig + 8, kSig);
}

std::optional<fs::path> resolveIconName(const std::string& icon, const std::vector<fs::path>& dataDirs) {
  std::error_code ec;
  if (!icon.empty() && icon.front() == '/') {
    fs::path p(icon);
    if (fs::is_regular_file(p, ec) && isPng(p)) return p;
    return std::nullopt;
  }
  // Icon names may carry an extension in sloppy entries; strip ".png".
  std::string name = icon;
  if (endsWithNoCase(name, ".png")) name.resize(name.size() - 4);
  static const char* kSizes[] = {"64x64", "72x72", "96x96", "128x128", "48x48", "256x256", "512x512", "32x32", "24x24", "16x16"};
  for (const char* size : kSizes) {
    for (const fs::path& dir : dataDirs) {
      fs::path p = dir / "icons" / "hicolor" / size / "apps" / (name + ".png");
      if (fs::is_regular_file(p, ec) && isPng(p)) return p;
    }
  }
  for (const fs::path& dir : dataDirs) {
    fs::path p = dir / "pixmaps" / (name + ".png");
    if (fs::is_regular_file(p, ec) && isPng(p)) return p;
  }
  return std::nullopt;
}

}  // namespace

std::optional<fs::path> findDesktopIconPng(const std::string& exePath, const std::vector<fs::path>& dataDirs) {
  if (exePath.empty()) return std::nullopt;
  const std::string exeBase = baseName(exePath);
  std::optional<std::string> byBase;
  std::error_code ec;
  for (const fs::path& dir : dataDirs) {
    fs::path apps = dir / "applications";
    if (!fs::is_directory(apps, ec)) continue;
    for (fs::recursive_directory_iterator it(apps, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
      if (!it->is_regular_file(ec) || it->path().extension() != ".desktop") continue;
      auto content = readFile(it->path());
      if (!content) continue;
      auto icon = desktopEntryValue(*content, "Icon");
      if (!icon || icon->empty()) continue;
      for (const char* key : {"TryExec", "Exec"}) {
        auto exec = desktopEntryValue(*content, key);
        if (!exec) continue;
        std::string prog = execProgram(*exec);
        if (prog.empty()) continue;
        if (prog == exePath) {
          // An exact path match wins over a basename match.
          if (auto p = resolveIconName(*icon, dataDirs)) return p;
        } else if (!byBase && baseName(prog) == exeBase) {
          byBase = *icon;
        }
      }
    }
  }
  if (byBase) return resolveIconName(*byBase, dataDirs);
  return std::nullopt;
}

}  // namespace shiba::platform::detail
