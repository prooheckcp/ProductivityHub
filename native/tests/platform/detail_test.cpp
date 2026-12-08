// Pure helpers behind every OS implementation (runs on all systems).
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>

#include <shiba/platform/url_scheme.hpp>
#include "common/platform_detail.hpp"

namespace fs = std::filesystem;
using namespace shiba::platform;
using namespace shiba::platform::detail;

namespace {

fs::path scratchDir(const char* tag) {
  std::random_device rd;
  fs::path dir = fs::temp_directory_path() / ("shiba-platform-" + std::string(tag) + "-" + std::to_string(rd()));
  fs::create_directories(dir);
  return dir;
}

void writeText(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

const std::string kPngBytes = std::string("\x89PNG\r\n\x1a\n", 8) + "rest";

}  // namespace

TEST_CASE("stripDotApp and stripTrailingSlash mirror the TS regexes") {
  CHECK(stripDotApp("Safari.app") == "Safari");
  CHECK(stripDotApp("Weird.APP") == "Weird");
  CHECK(stripDotApp("Code") == "Code");
  CHECK(stripDotApp("app") == "app");
  CHECK(stripTrailingSlash("/Applications/Safari.app/") == "/Applications/Safari.app");
  CHECK(stripTrailingSlash("/") == "/");
}

TEST_CASE("argv wire format round-trips, including empty arguments") {
  std::vector<std::string> args{"/usr/bin/shiba", "", "shibatrack://auth?code=a b", "--hidden"};
  CHECK(decodeArgs(encodeArgs(args)) == args);
  CHECK(decodeArgs("").empty());
}

TEST_CASE("deep link detection") {
  CHECK(isDeepLink("shibatrack://auth/callback?code=x"));
  CHECK(isDeepLink("shibatrack://"));
  CHECK_FALSE(isDeepLink("shibatrack:/x"));
  CHECK_FALSE(isDeepLink("https://shibatrack.app"));
  CHECK(findDeepLink({"C:\\app.exe", "--flag", "shibatrack://cb", "shibatrack://second"}) == "shibatrack://cb");
  CHECK_FALSE(findDeepLink({"app", "--hidden"}).has_value());
}

TEST_CASE("Windows command lines") {
  CHECK(windowsRunCommand("C:\\Program Files\\Shiba Track\\Shiba Track.exe") ==
        "\"C:\\Program Files\\Shiba Track\\Shiba Track.exe\" --hidden");
  CHECK(windowsUrlOpenCommand("C:\\x\\Shiba Track.exe") == "\"C:\\x\\Shiba Track.exe\" \"%1\"");
  CHECK(windowsQuoteArg("plain") == "plain");
  CHECK(windowsQuoteArg("") == "\"\"");
  CHECK(windowsQuoteArg("a b") == "\"a b\"");
  CHECK(windowsQuoteArg("a\"b") == "\"a\\\"b\"");
  CHECK(windowsQuoteArg("C:\\dir with space\\") == "\"C:\\dir with space\\\\\"");
}

TEST_CASE("desktop Exec quoting") {
  CHECK(desktopExecArg("/usr/bin/shiba") == "/usr/bin/shiba");
  CHECK(desktopExecArg("/opt/Shiba Track/shiba") == "\"/opt/Shiba Track/shiba\"");
  // A literal $ inside quotes: \$ by the quoting rule, then the string rule
  // doubles the backslash.
  CHECK(desktopExecArg("/a b/$x") == "\"/a b/\\\\$x\"");
  CHECK(desktopExecArg("/a/100%") == "/a/100%%");
  std::string entry = autostartDesktopEntry("/opt/Shiba Track/shiba");
  CHECK(desktopEntryValue(entry, "Exec") == "\"/opt/Shiba Track/shiba\" --hidden");
  CHECK(execProgram(*desktopEntryValue(entry, "Exec")) == "/opt/Shiba Track/shiba");
}

TEST_CASE("autostart enabled flags") {
  CHECK(autostartContentEnabled(autostartDesktopEntry("/x")));
  CHECK_FALSE(autostartContentEnabled("[Desktop Entry]\nHidden=true\n"));
  CHECK_FALSE(autostartContentEnabled("[Desktop Entry]\nX-GNOME-Autostart-enabled=false\n"));
  // Keys outside [Desktop Entry] are ignored.
  CHECK(autostartContentEnabled("[Desktop Entry]\nName=x\n[Other]\nHidden=true\n"));
}

TEST_CASE("Linux autostart file written into a scratch XDG_CONFIG_HOME") {
  fs::path dir = scratchDir("autostart");
  fs::path configHome = dir;
#if !defined(_WIN32)
  REQUIRE(setenv("XDG_CONFIG_HOME", dir.c_str(), 1) == 0);
  CHECK(xdgConfigHome() == dir);
#endif
  CHECK_FALSE(autostartFileEnabled(configHome));
  CHECK(setAutostartFile(configHome, "/opt/Shiba Track/shiba", true));
  fs::path file = dir / "autostart" / "shiba-track.desktop";
  CHECK(fs::exists(file));
  CHECK(autostartFileEnabled(configHome));
  CHECK(readFile(file) == autostartDesktopEntry("/opt/Shiba Track/shiba"));
  CHECK(setAutostartFile(configHome, "/opt/Shiba Track/shiba", false));
  CHECK_FALSE(fs::exists(file));
  CHECK(setAutostartFile(configHome, "/x", false));  // already off
#if !defined(_WIN32)
  unsetenv("XDG_CONFIG_HOME");
#endif
  fs::remove_all(dir);
}

TEST_CASE("mimeapps.list default is set without losing other lines") {
  CHECK(setMimeDefault("", "x-scheme-handler/shibatrack", "a.desktop") ==
        "[Default Applications]\nx-scheme-handler/shibatrack=a.desktop;\n");
  std::string existing =
      "[Added Associations]\ntext/plain=gedit.desktop;\n\n[Default Applications]\n"
      "x-scheme-handler/shibatrack=old.desktop;\ntext/html=firefox.desktop;\n";
  std::string updated = setMimeDefault(existing, "x-scheme-handler/shibatrack", "a.desktop");
  CHECK(updated ==
        "[Added Associations]\ntext/plain=gedit.desktop;\n\n[Default Applications]\n"
        "x-scheme-handler/shibatrack=a.desktop;\ntext/html=firefox.desktop;\n");
  std::string other = "[Added Associations]\ntext/plain=gedit.desktop;\n";
  CHECK(setMimeDefault(other, "m", "a.desktop") ==
        "[Added Associations]\ntext/plain=gedit.desktop;\n\n[Default Applications]\nm=a.desktop;\n");
}

TEST_CASE("URL handler files in scratch XDG folders") {
  fs::path dir = scratchDir("urlhandler");
  CHECK(writeUrlHandlerFiles(dir / "data", dir / "config", "/usr/bin/shiba-track"));
  auto entry = readFile(dir / "data" / "applications" / "shibatrack-handler.desktop");
  REQUIRE(entry);
  CHECK(desktopEntryValue(*entry, "MimeType") == "x-scheme-handler/shibatrack;");
  CHECK(desktopEntryValue(*entry, "Exec") == "/usr/bin/shiba-track %u");
  auto mime = readFile(dir / "config" / "mimeapps.list");
  REQUIRE(mime);
  CHECK(mime->find("x-scheme-handler/shibatrack=shibatrack-handler.desktop;") != std::string::npos);
  fs::remove_all(dir);
}

TEST_CASE("Linux icon lookup through desktop entries and hicolor") {
  fs::path dir = scratchDir("icons");
  fs::path share = dir / "share";
  writeText(share / "applications" / "firefox.desktop",
            "[Desktop Entry]\nName=Firefox\nExec=/usr/lib/firefox/firefox %u\nIcon=firefox\n");
  writeText(share / "applications" / "sub" / "code.desktop",
            "[Desktop Entry]\nName=Code\nExec=\"/usr/share/code/code\" --new\nIcon=vscode\n");
  writeText(share / "applications" / "svgonly.desktop", "[Desktop Entry]\nExec=svgonly\nIcon=svgonly\n");
  writeText(share / "icons" / "hicolor" / "48x48" / "apps" / "firefox.png", kPngBytes);
  writeText(share / "icons" / "hicolor" / "64x64" / "apps" / "firefox.png", kPngBytes);
  writeText(share / "pixmaps" / "vscode.png", kPngBytes);
  writeText(share / "icons" / "hicolor" / "scalable" / "apps" / "svgonly.svg", "<svg/>");
  std::vector<fs::path> dirs{share};

  auto ff = findDesktopIconPng("/usr/lib/firefox/firefox", dirs);
  REQUIRE(ff);
  CHECK(*ff == share / "icons" / "hicolor" / "64x64" / "apps" / "firefox.png");
  // Basename match when the exe path differs (e.g. /proc/<pid>/exe resolved elsewhere).
  auto code = findDesktopIconPng("/opt/elsewhere/code", dirs);
  REQUIRE(code);
  CHECK(*code == share / "pixmaps" / "vscode.png");
  CHECK_FALSE(findDesktopIconPng("/usr/bin/svgonly", dirs).has_value());
  CHECK_FALSE(findDesktopIconPng("/usr/bin/unknown", dirs).has_value());
  CHECK_FALSE(findDesktopIconPng("", dirs).has_value());
  fs::remove_all(dir);
}
