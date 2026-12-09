// CoreText glyph rasteriser: the UI's text drawn the way native macOS apps
// draw it (same outlines, variable-font instance, font smoothing and advances).
#include "shiba/platform/glyph_raster.hpp"

#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>

namespace shiba::platform {
namespace {

constexpr uint32_t tag(char a, char b, char c, char d) {
  return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) | (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
}
constexpr uint32_t kWght = tag('w', 'g', 'h', 't');
constexpr uint32_t kOpsz = tag('o', 'p', 's', 'z');

// Margin around the outline's bounds, in device pixels: font smoothing dilates
// stems by up to about a pixel, antialiasing adds one more.
constexpr int kPad = 2;

std::string stripDot(std::string s) { return (!s.empty() && s[0] == '.') ? s.substr(1) : s; }

struct Axis {
  double min = 0, max = 0, def = 0;
  bool present = false;
};

class MacGlyphSize final : public NativeGlyphSize {
 public:
  MacGlyphSize(CTFontRef font, float density) : font_(font), density_(density) {}
  ~MacGlyphSize() override {
    if (ctx_) CGContextRelease(ctx_);
    CFRelease(font_);
  }

  float ascent() const override { return static_cast<float>(CTFontGetAscent(font_)); }
  float descent() const override { return static_cast<float>(CTFontGetDescent(font_)); }

  float advance(unsigned glyph) const override {
    CGGlyph g = static_cast<CGGlyph>(glyph);
    CGSize adv = CGSizeZero;
    CTFontGetAdvancesForGlyphs(font_, kCTFontOrientationHorizontal, &g, &adv, 1);
    return static_cast<float>(adv.width);
  }

  bool rasterize(unsigned glyph, bool lightText, GlyphBitmap& out) override {
    out = GlyphBitmap{};
    CGGlyph g = static_cast<CGGlyph>(glyph);
    const CGRect box = CTFontGetBoundingRectsForGlyphs(font_, kCTFontOrientationHorizontal, &g, nullptr, 1);
    if (CGRectIsEmpty(box) || CGRectIsNull(box)) return false;
    const double d = density_;
    const int x0 = static_cast<int>(std::floor(CGRectGetMinX(box) * d)) - kPad;
    const int x1 = static_cast<int>(std::ceil(CGRectGetMaxX(box) * d)) + kPad;
    const int y0 = static_cast<int>(std::floor(CGRectGetMinY(box) * d)) - kPad;
    const int y1 = static_cast<int>(std::ceil(CGRectGetMaxY(box) * d)) + kPad;
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return false;

    if (!ensureContext(w, h)) return false;
    CGContextRef c = ctx_;
    const size_t stride = CGBitmapContextGetBytesPerRow(c);
    unsigned char* px = static_cast<unsigned char*>(CGBitmapContextGetData(c));

    // CoreText picks the amount of smoothing (stem dilation) from the text
    // colour, so draw opaque text in the wanted tone on the opposite one and
    // read the coverage back: white on black, or black on white inverted.
    // Antialiasing is greyscale, so R = G = B.
    CGContextSaveGState(c);
    CGContextSetGrayFillColor(c, lightText ? 0.0 : 1.0, 1.0);
    CGContextFillRect(c, CGRectMake(0, 0, w, h));
    CGContextSetGrayFillColor(c, lightText ? 1.0 : 0.0, 1.0);
    CGContextSetShouldAntialias(c, true);
    CGContextSetAllowsFontSmoothing(c, true);
    CGContextSetShouldSmoothFonts(c, true);
    // The pen sits on a device pixel corner, as ImGui places it.
    CGContextSetAllowsFontSubpixelPositioning(c, false);
    CGContextSetShouldSubpixelPositionFonts(c, false);
    CGContextSetAllowsFontSubpixelQuantization(c, false);
    CGContextSetShouldSubpixelQuantizeFonts(c, false);
    CGContextScaleCTM(c, d, d);
    const CGPoint pen = CGPointMake(-x0 / d, -y0 / d);
    CTFontDrawGlyphs(font_, &g, &pen, 1, c);
    CGContextRestoreGState(c);
    CGContextFlush(c);

    // Coverage, then trim empty borders. Row 0 of the bitmap is its top.
    std::vector<unsigned char> cov(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y) {
      // CG's origin is bottom-left: the w x h corner drawn into is the last rows.
      const unsigned char* row = px + static_cast<size_t>(ctxH_ - h + y) * stride;
      unsigned char* dst = cov.data() + static_cast<size_t>(y) * w;
      for (int x = 0; x < w; ++x) {
        const unsigned char v = row[x * 4 + 1];
        dst[x] = lightText ? v : static_cast<unsigned char>(255 - v);
      }
    }
    int top = 0, bottom = h, left = 0, right = w;
    auto rowEmpty = [&](int y) {
      const unsigned char* r = cov.data() + static_cast<size_t>(y) * w;
      return std::all_of(r, r + w, [](unsigned char v) { return v == 0; });
    };
    auto colEmpty = [&](int x) {
      for (int y = top; y < bottom; ++y)
        if (cov[static_cast<size_t>(y) * w + x] != 0) return false;
      return true;
    };
    while (top < bottom && rowEmpty(top)) ++top;
    while (bottom > top && rowEmpty(bottom - 1)) --bottom;
    if (top == bottom) return false;
    while (left < right && colEmpty(left)) ++left;
    while (right > left && colEmpty(right - 1)) --right;

    out.width = right - left;
    out.height = bottom - top;
    out.left = x0 + left;
    out.top = y1 - top;
    out.alpha.resize(static_cast<size_t>(out.width) * out.height);
    for (int y = 0; y < out.height; ++y)
      std::copy_n(cov.data() + static_cast<size_t>(y + top) * w + left, out.width,
                  out.alpha.data() + static_cast<size_t>(y) * out.width);
    return true;
  }

 private:
  // One scratch context per size, grown as needed.
  bool ensureContext(int w, int h) {
    if (ctx_ && w <= ctxW_ && h <= ctxH_) return true;
    if (ctx_) CGContextRelease(ctx_);
    ctx_ = nullptr;
    ctxW_ = std::max(w, ctxW_);
    ctxH_ = std::max(h, ctxH_);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    ctx_ = CGBitmapContextCreate(nullptr, ctxW_, ctxH_, 8, 0, cs, kCGImageAlphaNoneSkipLast);
    CGColorSpaceRelease(cs);
    return ctx_ != nullptr;
  }

  CTFontRef font_;
  float density_;
  CGContextRef ctx_ = nullptr;
  int ctxW_ = 0, ctxH_ = 0;
};

class MacGlyphFace final : public NativeGlyphFace {
 public:
  MacGlyphFace(CTFontDescriptorRef desc, CTFontRef probe, Axis opsz)
      : desc_(desc), probe_(probe), opsz_(opsz) {}
  ~MacGlyphFace() override {
    CFRelease(probe_);
    CFRelease(desc_);
  }

  unsigned glyphIndex(char32_t cp) const override {
    UniChar u[2];
    CGGlyph g[2] = {0, 0};
    CFIndex n = 1;
    if (cp >= 0x10000) {
      if (cp > 0x10FFFF) return 0;
      const char32_t v = cp - 0x10000;
      u[0] = static_cast<UniChar>(0xD800 + (v >> 10));
      u[1] = static_cast<UniChar>(0xDC00 + (v & 0x3FF));
      n = 2;
    } else {
      if (cp >= 0xD800 && cp <= 0xDFFF) return 0;
      u[0] = static_cast<UniChar>(cp);
    }
    if (!CTFontGetGlyphsForCharacters(probe_, u, g, n)) return 0;
    return g[0];
  }

  unsigned glyphCount() const override { return static_cast<unsigned>(CTFontGetGlyphCount(probe_)); }

  float boxScale() const override {
    const double size = CTFontGetSize(probe_);
    return size > 0 ? static_cast<float>((CTFontGetAscent(probe_) + CTFontGetDescent(probe_)) / size) : 1.2f;
  }

  std::unique_ptr<NativeGlyphSize> sized(float emPoints, float density) const override {
    if (!(emPoints > 0) || !(density > 0)) return nullptr;
    CTFontDescriptorRef desc = desc_;
    CTFontDescriptorRef owned = nullptr;
    if (opsz_.present) {
      // Optical size follows the point size, as CoreText does for system text.
      const double v = std::clamp<double>(emPoints, opsz_.min, opsz_.max);
      owned = CTFontDescriptorCreateCopyWithVariation(desc_, (__bridge CFNumberRef) @(kOpsz), v);
      if (owned) desc = owned;
    }
    CTFontRef font = CTFontCreateWithFontDescriptor(desc, emPoints, nullptr);
    if (owned) CFRelease(owned);
    if (font == nullptr) return nullptr;
    return std::make_unique<MacGlyphSize>(font, density);
  }

 private:
  CTFontDescriptorRef desc_;
  CTFontRef probe_;
  Axis opsz_;
};

Axis axisOf(CTFontRef font, uint32_t which) {
  Axis a;
  NSArray* axes = (__bridge_transfer NSArray*)CTFontCopyVariationAxes(font);
  for (NSDictionary* ax in axes) {
    NSNumber* id = ax[(__bridge NSString*)kCTFontVariationAxisIdentifierKey];
    if (id == nil || id.unsignedIntValue != which) continue;
    a.present = true;
    a.min = [ax[(__bridge NSString*)kCTFontVariationAxisMinimumValueKey] doubleValue];
    a.max = [ax[(__bridge NSString*)kCTFontVariationAxisMaximumValueKey] doubleValue];
    a.def = [ax[(__bridge NSString*)kCTFontVariationAxisDefaultValueKey] doubleValue];
  }
  return a;
}

// Parsing a font file into descriptors costs ~10 ms for the system font (one
// file holding every weight), so it happens once per file (the bytes are a
// mapping that lives as long as the process; faces are opened for each weight).
CFArrayRef descriptorsFor(const void* data, size_t size) {
  static std::mutex mutex;
  static std::map<std::pair<const void*, size_t>, CFArrayRef> cache;
  std::lock_guard<std::mutex> lock(mutex);
  auto it = cache.find({data, size});
  if (it != cache.end()) return it->second;
  CFDataRef bytes = CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, static_cast<const UInt8*>(data),
                                                static_cast<CFIndex>(size), kCFAllocatorNull);
  if (bytes == nullptr) return nullptr;
  CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromData(bytes);
  CFRelease(bytes);
  if (descs != nullptr && CFArrayGetCount(descs) == 0) {
    CFRelease(descs);
    descs = nullptr;
  }
  cache.emplace(std::make_pair(data, size), descs);  // kept, like the mapping
  return descs;
}

}  // namespace

std::unique_ptr<NativeGlyphFace> NativeGlyphFace::create(const void* data, size_t size, int faceIndex,
                                                         const std::string& postScriptName, float weight) {
  if (data == nullptr || size == 0) return nullptr;
  @autoreleasepool {
    // The bytes are the caller's (a memory-mapped font file that outlives the face).
    NSArray* descs = (__bridge NSArray*)descriptorsFor(data, size);
    if (descs.count == 0) return nullptr;

    // Faces of a collection, or named instances of a variable font.
    CTFontDescriptorRef pick = nullptr;
    const std::string want = stripDot(postScriptName);
    if (!want.empty()) {
      for (id d in descs) {
        NSString* ps = (__bridge_transfer NSString*)CTFontDescriptorCopyAttribute((__bridge CTFontDescriptorRef)d,
                                                                                  kCTFontNameAttribute);
        if (ps == nil) continue;
        const std::string have = stripDot(ps.UTF8String);
        if (have == want || (want.size() >= 24 && have.compare(0, want.size(), want) == 0)) {
          pick = (__bridge CTFontDescriptorRef)d;
          break;
        }
      }
    }
    if (pick == nullptr) {
      const NSUInteger i = faceIndex >= 0 && static_cast<NSUInteger>(faceIndex) < descs.count ? faceIndex : 0;
      pick = (__bridge CTFontDescriptorRef)descs[i];
    }

    CTFontRef probe = CTFontCreateWithFontDescriptor(pick, 64.0, nullptr);
    if (probe == nullptr) return nullptr;
    const Axis wght = axisOf(probe, kWght);
    const Axis opsz = axisOf(probe, kOpsz);
    CTFontDescriptorRef desc = static_cast<CTFontDescriptorRef>(CFRetain(pick));
    if (weight > 0 && wght.present) {
      const double v = std::clamp<double>(weight, wght.min, wght.max);
      if (CTFontDescriptorRef w = CTFontDescriptorCreateCopyWithVariation(desc, (__bridge CFNumberRef) @(kWght), v)) {
        CFRelease(desc);
        desc = w;
        CFRelease(probe);
        probe = CTFontCreateWithFontDescriptor(desc, 64.0, nullptr);
        if (probe == nullptr) {
          CFRelease(desc);
          return nullptr;
        }
      }
    }
    return std::make_unique<MacGlyphFace>(desc, probe, opsz);
  }
}

}  // namespace shiba::platform
