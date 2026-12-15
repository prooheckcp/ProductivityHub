#include <shiba/platform/app_icons.hpp>

#import <AppKit/AppKit.h>

#include "common/platform_detail.hpp"

namespace shiba::platform {

std::optional<std::vector<std::uint8_t>> appIconPng(const std::string& appPath) {
  @autoreleasepool {
    // TS: `if (!appPath.endsWith('.app')) return null`. A trailing slash (the
    // form AppleScript's POSIX path gives for bundles) is accepted too.
    const std::string path = detail::stripTrailingSlash(appPath);
    if (!detail::endsWithNoCase(path, ".app")) return std::nullopt;
    NSString* nsPath = [NSString stringWithUTF8String:path.c_str()];
    if (!nsPath) return std::nullopt;
    BOOL isDir = NO;
    if (![[NSFileManager defaultManager] fileExistsAtPath:nsPath isDirectory:&isDir] || !isDir) return std::nullopt;

    // Unlike the TS (loose .icns + sips), iconForFile also covers apps whose
    // icon lives only in an asset catalog, where the TS returned null.
    NSImage* icon = [[NSWorkspace sharedWorkspace] iconForFile:nsPath];
    if (!icon) return std::nullopt;

    const int size = kAppIconSize;
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef cg = CGBitmapContextCreate(nullptr, size, size, 8, 0, srgb,
                                            static_cast<uint32_t>(kCGImageAlphaPremultipliedLast));
    CGColorSpaceRelease(srgb);
    if (!cg) return std::nullopt;
    CGContextClearRect(cg, CGRectMake(0, 0, size, size));
    CGContextSetInterpolationQuality(cg, kCGInterpolationHigh);

    NSGraphicsContext* ctx = [NSGraphicsContext graphicsContextWithCGContext:cg flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [icon drawInRect:NSMakeRect(0, 0, size, size)
            fromRect:NSZeroRect
           operation:NSCompositingOperationSourceOver
            fraction:1.0];
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];

    CGImageRef image = CGBitmapContextCreateImage(cg);
    CGContextRelease(cg);
    if (!image) return std::nullopt;
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:image];
    CGImageRelease(image);
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    if (png.length == 0) return std::nullopt;
    const auto* bytes = static_cast<const std::uint8_t*>(png.bytes);
    return std::vector<std::uint8_t>(bytes, bytes + png.length);
  }
}

}  // namespace shiba::platform
