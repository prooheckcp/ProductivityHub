// macOS system font lookup through AppKit/CoreText: ask for the font the way
// Chromium does for each CSS stack, then report the file it lives in.
#include "shiba/platform/fonts.hpp"

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace shiba::platform {
namespace {

NSFontWeight nsWeight(int css) {
  if (css >= 700) return NSFontWeightBold;
  if (css >= 600) return NSFontWeightSemibold;
  if (css >= 500) return NSFontWeightMedium;
  return NSFontWeightRegular;
}

NSFont* familyFont(NSString* family, int css) {
  NSDictionary* attrs = @{
    NSFontFamilyAttribute : family,
    NSFontTraitsAttribute : @{NSFontWeightTrait : @(nsWeight(css))},
  };
  NSFontDescriptor* desc = [NSFontDescriptor fontDescriptorWithFontAttributes:attrs];
  NSFont* font = [NSFont fontWithDescriptor:desc size:14];
  // CoreText quietly substitutes another family when the asked one is missing.
  if (font == nil || ![font.familyName isEqualToString:family]) return nil;
  return font;
}

NSFont* fontFor(FontRole role, int css) {
  const NSFontWeight w = nsWeight(css);
  switch (role) {
    case FontRole::Sans:
      return [NSFont systemFontOfSize:14 weight:w];
    case FontRole::Rounded: {
      NSFont* base = [NSFont systemFontOfSize:14 weight:w];
      NSFontDescriptor* d = [base.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignRounded];
      return d ? [NSFont fontWithDescriptor:d size:14] : base;
    }
    case FontRole::Mono:
      return [NSFont monospacedSystemFontOfSize:14 weight:w];
    case FontRole::Serif:
      return familyFont(@"Georgia", css);
    case FontRole::Comic: {
      NSFont* f = familyFont(@"Comic Sans MS", css);
      return f ? f : familyFont(@"Chalkboard SE", css);
    }
    case FontRole::Arial: {
      NSFont* f = familyFont(@"Arial", css);
      return f ? f : familyFont(@"Helvetica Neue", css);
    }
    case FontRole::Japanese: {
      NSFont* f = familyFont(@"Hiragino Sans", css);
      return f ? f : familyFont(@"Hiragino Kaku Gothic ProN", css);
    }
    case FontRole::Chinese: {
      NSFont* f = familyFont(@"PingFang SC", css);
      return f ? f : familyFont(@"Hiragino Sans GB", css);
    }
  }
  return nil;
}

}  // namespace

std::optional<FontFace> systemFontPath(FontRole role, int cssWeight) {
  @autoreleasepool {
    NSFont* font = fontFor(role, cssWeight);
    if (font == nil) return std::nullopt;
    CFTypeRef url = CTFontCopyAttribute((__bridge CTFontRef)font, kCTFontURLAttribute);
    if (url == nullptr && role == FontRole::Mono) {
      // The monospaced system font has no file URL; use its file directly
      // (SF Mono, as the CSS ui-monospace stack resolves), then Menlo.
      for (const char* path : {"/System/Library/Fonts/SFNSMono.ttf", "/System/Library/Fonts/Menlo.ttc"}) {
        if (access(path, R_OK) == 0) {
          FontFace face;
          face.path = path;
          face.weight = cssWeight;
          return face;
        }
      }
      return std::nullopt;
    }
    if (url == nullptr) return std::nullopt;
    NSURL* nsurl = (__bridge_transfer NSURL*)url;
    if (!nsurl.isFileURL || nsurl.path == nil) return std::nullopt;
    FontFace face;
    face.path = nsurl.path.UTF8String;
    face.postScriptName = font.fontName.UTF8String;
    face.weight = cssWeight;
    return face;
  }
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
