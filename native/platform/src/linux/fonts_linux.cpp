// Linux system font lookup without fontconfig: index the standard font
// folders once by file name, then walk each CSS stack's Linux members.
#include "shiba/platform/fonts.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace shiba::platform {
namespace {

struct Candidate {
  const char* file;
  const char* postScriptName;
};

const std::unordered_map<std::string, std::string>& fontIndex() {
  static std::unordered_map<std::string, std::string> index;
  static std::once_flag once;
  std::call_once(once, [] {
    std::vector<std::filesystem::path> roots = {"/usr/share/fonts", "/usr/local/share/fonts"};
    if (const char* home = std::getenv("HOME")) {
      roots.emplace_back(std::filesystem::path(home) / ".local/share/fonts");
      roots.emplace_back(std::filesystem::path(home) / ".fonts");
    }
    for (const auto& root : roots) {
      std::error_code ec;
      if (!std::filesystem::is_directory(root, ec)) continue;
      for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
           it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        index.emplace(it->path().filename().string(), it->path().string());
      }
    }
  });
  return index;
}

std::optional<FontFace> firstExisting(std::initializer_list<Candidate> list, int weight) {
  const auto& index = fontIndex();
  for (const Candidate& c : list) {
    auto it = index.find(c.file);
    if (it != index.end()) return FontFace{it->second, c.postScriptName, weight};
  }
  return std::nullopt;
}

}  // namespace

std::optional<FontFace> systemFontPath(FontRole role, int w) {
  const bool semi = w >= 550;
  const bool medium = w >= 500;
  switch (role) {
    case FontRole::Sans:
    case FontRole::Rounded:
      if (semi)
        return firstExisting({{"Inter-SemiBold.ttf", ""}, {"Roboto-Bold.ttf", ""}, {"NotoSans-SemiBold.ttf", ""},
                              {"NotoSans-Bold.ttf", ""}, {"DejaVuSans-Bold.ttf", ""}, {"LiberationSans-Bold.ttf", ""}}, w);
      if (medium)
        return firstExisting({{"Inter-Medium.ttf", ""}, {"Roboto-Medium.ttf", ""}, {"NotoSans-Medium.ttf", ""},
                              {"NotoSans-Regular.ttf", ""}, {"DejaVuSans.ttf", ""}, {"LiberationSans-Regular.ttf", ""}}, w);
      return firstExisting({{"Inter-Regular.ttf", ""}, {"Roboto-Regular.ttf", ""}, {"NotoSans-Regular.ttf", ""},
                            {"DejaVuSans.ttf", ""}, {"LiberationSans-Regular.ttf", ""}}, w);
    case FontRole::Serif:
      return semi ? firstExisting({{"Georgia_Bold.ttf", ""}, {"LiberationSerif-Bold.ttf", ""}, {"DejaVuSerif-Bold.ttf", ""}}, w)
                  : firstExisting({{"Georgia.ttf", ""}, {"LiberationSerif-Regular.ttf", ""}, {"DejaVuSerif.ttf", ""}}, w);
    case FontRole::Mono:
      return semi ? firstExisting({{"CascadiaCode.ttf", ""}, {"DejaVuSansMono-Bold.ttf", ""}, {"LiberationMono-Bold.ttf", ""}}, w)
                  : firstExisting({{"CascadiaCode.ttf", ""}, {"DejaVuSansMono.ttf", ""}, {"LiberationMono-Regular.ttf", ""}}, w);
    case FontRole::Comic:
      return semi ? firstExisting({{"ComicNeue-Bold.ttf", ""}, {"Comic_Sans_MS_Bold.ttf", ""}}, w)
                  : firstExisting({{"ComicNeue-Regular.ttf", ""}, {"Comic_Sans_MS.ttf", ""}}, w);
    case FontRole::Arial:
      return semi ? firstExisting({{"Arial_Bold.ttf", ""}, {"LiberationSans-Bold.ttf", ""}}, w)
                  : firstExisting({{"Arial.ttf", ""}, {"LiberationSans-Regular.ttf", ""}}, w);
    case FontRole::Japanese:
      return semi ? firstExisting({{"NotoSansCJK-Bold.ttc", "NotoSansCJKjp-Bold"}, {"NotoSansCJK-Regular.ttc", "NotoSansCJKjp-Regular"},
                                   {"NotoSansCJKjp-Bold.otf", ""}, {"NotoSansJP-Bold.otf", ""}}, w)
                  : firstExisting({{"NotoSansCJK-Regular.ttc", "NotoSansCJKjp-Regular"}, {"NotoSansCJKjp-Regular.otf", ""},
                                   {"NotoSansJP-Regular.otf", ""}}, w);
    case FontRole::Chinese:
      return semi ? firstExisting({{"NotoSansCJK-Bold.ttc", "NotoSansCJKsc-Bold"}, {"NotoSansCJK-Regular.ttc", "NotoSansCJKsc-Regular"},
                                   {"NotoSansCJKsc-Bold.otf", ""}, {"NotoSansSC-Bold.otf", ""}}, w)
                  : firstExisting({{"NotoSansCJK-Regular.ttc", "NotoSansCJKsc-Regular"}, {"NotoSansCJKsc-Regular.otf", ""},
                                   {"NotoSansSC-Regular.otf", ""}}, w);
  }
  return std::nullopt;
}

MappedFile::~MappedFile() {
  if (data_ != nullptr) munmap(const_cast<unsigned char*>(data_), size_);
}

std::unique_ptr<MappedFile> MappedFile::open(const std::string& path) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return nullptr;
  struct stat st {};
  if (fstat(fd, &st) != 0 || st.st_size <= 0) {
    ::close(fd);
    return nullptr;
  }
  void* p = mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
  ::close(fd);
  if (p == MAP_FAILED) return nullptr;
  std::unique_ptr<MappedFile> file(new MappedFile());
  file->data_ = static_cast<const unsigned char*>(p);
  file->size_ = static_cast<size_t>(st.st_size);
  return file;
}

}  // namespace shiba::platform
