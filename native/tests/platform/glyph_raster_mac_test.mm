// CoreText glyph rasteriser: bitmaps come out non-empty and advances match the
// fonts native apps use (the system font and Comic Sans at the same size).
#include <doctest/doctest.h>

#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>

#include <shiba/platform/fonts.hpp>
#include <shiba/platform/glyph_raster.hpp>

using namespace shiba::platform;

namespace {

CGGlyph nativeGlyph(CTFontRef f, UniChar c) {
  CGGlyph g = 0;
  CTFontGetGlyphsForCharacters(f, &c, &g, 1);
  return g;
}

// NativeGlyphFace::create wants bytes that live as long as the process.
const MappedFile* mapForever(const std::string& path) {
  static std::map<std::string, std::unique_ptr<MappedFile>> files;
  auto& f = files[path];
  if (!f) f = MappedFile::open(path);
  return f.get();
}

double nativeAdvance(CTFontRef f, CGGlyph g) {
  CGSize adv = CGSizeZero;
  CTFontGetAdvancesForGlyphs(f, kCTFontOrientationHorizontal, &g, &adv, 1);
  return adv.width;
}

}  // namespace

TEST_CASE("CoreText rasteriser: system font glyphs and advances") {
  @autoreleasepool {
    auto ff = systemFontPath(FontRole::Sans, 400);
    REQUIRE(ff.has_value());
    const MappedFile* file = mapForever(ff->path);
    REQUIRE(file != nullptr);
    for (int weight : {400, 600, 700}) {
      CAPTURE(weight);
      auto face = NativeGlyphFace::create(file->data(), file->size(), 0, ff->postScriptName, static_cast<float>(weight));
      REQUIRE(face != nullptr);
      CHECK(face->glyphCount() > 100);
      CHECK(face->boxScale() > 1.0f);
      CHECK(face->boxScale() < 1.6f);
      CHECK(face->glyphIndex(U'\U0001F600') == 0);  // no emoji in SF: falls through to the next source

      const NSFontWeight nsw = weight >= 700 ? NSFontWeightBold : weight >= 600 ? NSFontWeightSemibold : NSFontWeightRegular;
      CTFontRef native = (__bridge CTFontRef)[NSFont systemFontOfSize:13.5 weight:nsw];
      auto sized = face->sized(13.5f, 2.0f);
      REQUIRE(sized != nullptr);
      CHECK(sized->ascent() == doctest::Approx(CTFontGetAscent(native)).epsilon(0.01));
      CHECK(sized->descent() == doctest::Approx(CTFontGetDescent(native)).epsilon(0.01));
      double ours = 0, theirs = 0;
      for (UniChar c : u"Tracked on timers today 0123456789") {
        if (c == 0) break;
        const unsigned g = face->glyphIndex(c);
        REQUIRE(g != 0);
        CHECK(g == nativeGlyph(native, c));
        ours += sized->advance(g);
        theirs += nativeAdvance(native, static_cast<CGGlyph>(g));
      }
      // NSFont's semibold/bold are named weights (590/700 on SF), close to the
      // CSS 600/700 the UI asks for; regular is the same instance.
      CHECK(ours == doctest::Approx(theirs).epsilon(weight == 400 ? 0.001 : 0.02));

      GlyphBitmap bm;
      const unsigned h = face->glyphIndex(U'H');
      for (bool light : {false, true}) {
        REQUIRE(sized->rasterize(h, light, bm));
        CHECK(bm.width > 4);
        CHECK(bm.height > 10);
        CHECK(bm.alpha.size() == static_cast<size_t>(bm.width) * bm.height);
        // Cap height of SF at 13.5pt is ~9.6pt = ~19 device pixels at 2x.
        CHECK(bm.top >= 18);
        CHECK(bm.top <= 22);
        CHECK(bm.left >= -2);
        CHECK(*std::max_element(bm.alpha.begin(), bm.alpha.end()) > 240);
      }
      CHECK_FALSE(sized->rasterize(face->glyphIndex(U' '), false, bm));
      CHECK(bm.alpha.empty());
    }
  }
}

TEST_CASE("CoreText rasteriser: light text gets more smoothing than dark") {
  @autoreleasepool {
    auto ff = systemFontPath(FontRole::Sans, 400);
    REQUIRE(ff.has_value());
    const MappedFile* file = mapForever(ff->path);
    REQUIRE(file != nullptr);
    auto face = NativeGlyphFace::create(file->data(), file->size(), 0, ff->postScriptName, 400);
    REQUIRE(face != nullptr);
    auto sized = face->sized(13.0f, 2.0f);
    REQUIRE(sized != nullptr);
    auto ink = [&](bool light) {
      double sum = 0;
      for (char32_t c : U"Hamburgefonstiv") {
        if (c == 0) break;
        GlyphBitmap bm;
        if (sized->rasterize(face->glyphIndex(c), light, bm))
          for (unsigned char a : bm.alpha) sum += a;
      }
      return sum;
    };
    const double dark = ink(false), light = ink(true);
    CHECK(dark > 0);
    CHECK(light >= dark);
  }
}

TEST_CASE("CoreText rasteriser: static face (Comic Sans) matches CTFont") {
  @autoreleasepool {
    auto ff = systemFontPath(FontRole::Comic, 400);
    if (!ff || ff->postScriptName.empty()) return;  // not installed
    const MappedFile* file = mapForever(ff->path);
    REQUIRE(file != nullptr);
    auto face = NativeGlyphFace::create(file->data(), file->size(), 0, ff->postScriptName, 400);
    REQUIRE(face != nullptr);
    CTFontRef native = CTFontCreateWithName((__bridge CFStringRef)[NSString stringWithUTF8String:ff->postScriptName.c_str()],
                                            14.0, nullptr);
    REQUIRE(native != nullptr);
    auto sized = face->sized(14.0f, 2.0f);
    REQUIRE(sized != nullptr);
    for (UniChar c : u"Tracked 09") {
      if (c == 0) break;
      const unsigned g = face->glyphIndex(c);
      REQUIRE(g != 0);
      CHECK(g == nativeGlyph(native, c));
      CHECK(sized->advance(g) == doctest::Approx(nativeAdvance(native, static_cast<CGGlyph>(g))).epsilon(0.001));
    }
    CFRelease(native);
  }
}

TEST_CASE("CoreText rasteriser: unreadable data") {
  static const unsigned char junk[64] = {1, 2, 3};  // lives as long as the process, as create() wants
  CHECK(NativeGlyphFace::create(junk, sizeof junk, 0, "", 0) == nullptr);
  CHECK(NativeGlyphFace::create(nullptr, 0, 0, "", 0) == nullptr);
}
