// Windows system font lookup: the CSS stacks' Windows members live at fixed
// file names under %WINDIR%\Fonts.
#include "shiba/platform/fonts.hpp"

#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <initializer_list>

namespace shiba::platform {
namespace {

struct Candidate {
  const char* file;
  const char* postScriptName;
};

std::filesystem::path fontsDir() {
  const char* windir = std::getenv("WINDIR");
  return std::filesystem::path(windir ? windir : "C:\\Windows") / "Fonts";
}

std::optional<FontFace> firstExisting(std::initializer_list<Candidate> list, int weight) {
  const auto dir = fontsDir();
  for (const Candidate& c : list) {
    std::error_code ec;
    const auto p = dir / c.file;
    if (std::filesystem::exists(p, ec)) return FontFace{p.string(), c.postScriptName, weight};
  }
  return std::nullopt;
}

}  // namespace

std::optional<FontFace> systemFontPath(FontRole role, int w) {
  const bool bold = w >= 700;
  const bool semi = w >= 550;
  switch (role) {
    case FontRole::Sans:
    case FontRole::Rounded:
      if (bold) return firstExisting({{"segoeuib.ttf", "SegoeUI-Bold"}, {"seguisb.ttf", "SegoeUI-Semibold"}}, w);
      if (semi) return firstExisting({{"seguisb.ttf", "SegoeUI-Semibold"}, {"segoeuib.ttf", "SegoeUI-Bold"}}, w);
      return firstExisting({{"segoeui.ttf", "SegoeUI"}}, w);
    case FontRole::Serif:
      return semi ? firstExisting({{"georgiab.ttf", ""}, {"timesbd.ttf", ""}}, w)
                  : firstExisting({{"georgia.ttf", ""}, {"times.ttf", ""}}, w);
    case FontRole::Mono:
      return semi ? firstExisting({{"CascadiaMono.ttf", ""}, {"CascadiaCode.ttf", ""}, {"consolab.ttf", ""}}, w)
                  : firstExisting({{"CascadiaMono.ttf", ""}, {"CascadiaCode.ttf", ""}, {"consola.ttf", ""}}, w);
    case FontRole::Comic:
      return semi ? firstExisting({{"comicbd.ttf", ""}, {"comic.ttf", ""}}, w) : firstExisting({{"comic.ttf", ""}}, w);
    case FontRole::Arial:
      return semi ? firstExisting({{"arialbd.ttf", ""}, {"arial.ttf", ""}}, w) : firstExisting({{"arial.ttf", ""}}, w);
    case FontRole::Japanese:
      return semi ? firstExisting({{"YuGothB.ttc", "YuGothic-Bold"}, {"YuGothM.ttc", "YuGothic-Medium"}, {"msgothic.ttc", ""}}, w)
                  : firstExisting({{"YuGothM.ttc", "YuGothic-Medium"}, {"YuGothR.ttc", "YuGothic-Regular"}, {"msgothic.ttc", ""}}, w);
    case FontRole::Chinese:
      return semi ? firstExisting({{"msyhbd.ttc", "MicrosoftYaHei-Bold"}, {"msyh.ttc", "MicrosoftYaHei"}, {"simsun.ttc", ""}}, w)
                  : firstExisting({{"msyh.ttc", "MicrosoftYaHei"}, {"simsun.ttc", ""}}, w);
  }
  return std::nullopt;
}

MappedFile::~MappedFile() {
  if (data_ != nullptr) UnmapViewOfFile(data_);
  if (handle_ != nullptr) CloseHandle(static_cast<HANDLE>(handle_));
}

std::unique_ptr<MappedFile> MappedFile::open(const std::string& path) {
  const int len = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
  if (len <= 0) return nullptr;
  std::wstring wide(static_cast<size_t>(len), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), len);
  HANDLE file = CreateFileW(wide.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return nullptr;
  LARGE_INTEGER size{};
  if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0) {
    CloseHandle(file);
    return nullptr;
  }
  HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
  CloseHandle(file);
  if (mapping == nullptr) return nullptr;
  const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
  if (view == nullptr) {
    CloseHandle(mapping);
    return nullptr;
  }
  std::unique_ptr<MappedFile> out(new MappedFile());
  out->data_ = static_cast<const unsigned char*>(view);
  out->size_ = static_cast<size_t>(size.QuadPart);
  out->handle_ = mapping;
  return out;
}

}  // namespace shiba::platform
