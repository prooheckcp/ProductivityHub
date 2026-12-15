// System font lookup for the UI. The UI never ships font files: it maps the
// families of the Electron app's CSS font stacks (theme/ThemeContext.tsx
// FONT_STACKS) and the CJK fallbacks onto files that already exist on the
// machine, and memory-maps them so only the glyph pages actually used stay
// resident.
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>

namespace shiba::platform {

// One role per CSS font stack in FONT_STACKS, plus the fallbacks the browser
// would reach for CJK text.
enum class FontRole {
  Sans,      // 'system': -apple-system / Segoe UI / Inter, Roboto, ...
  Serif,     // 'serif': Georgia
  Rounded,   // 'rounded': ui-rounded / SF Pro Rounded / Segoe UI
  Mono,      // 'mono': ui-monospace / SF Mono / Cascadia Code
  Comic,     // 'comic': Comic Sans MS / Chalkboard SE / Comic Neue
  Arial,     // 'arial': Arial / Helvetica Neue
  Japanese,  // mac: Hiragino Sans, win: Yu Gothic, linux: Noto Sans CJK JP
  Chinese,   // mac: PingFang SC,   win: Microsoft YaHei, linux: Noto Sans CJK SC
};

struct FontFace {
  std::string path;            // absolute path of a .ttf/.otf/.ttc file
  // PostScript name of the wanted face, when known. Picks the face inside a
  // collection (.ttc) or the named instance of a variable font (macOS SF).
  std::string postScriptName;
  int weight = 400;            // CSS weight this face was resolved for
};

// Best installed face for a role at a CSS weight (400, 500, 600, 700...).
// nullopt when nothing suitable is installed; the caller falls back to Sans.
std::optional<FontFace> systemFontPath(FontRole role, int cssWeight);

// A read-only memory mapping of a whole file. Font data must outlive the
// ImGui font atlas, so the UI keeps these alive for as long as a font uses it.
class MappedFile {
 public:
  ~MappedFile();
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;

  const unsigned char* data() const { return data_; }
  size_t size() const { return size_; }

  // nullptr when the file cannot be opened or mapped.
  static std::unique_ptr<MappedFile> open(const std::string& path);

 private:
  MappedFile() = default;
  const unsigned char* data_ = nullptr;
  size_t size_ = 0;
  [[maybe_unused]] void* handle_ = nullptr;  // OS mapping handle where the OS needs one (Windows)
};

}  // namespace shiba::platform
