// Shapes the square source artwork into Apple's app-icon grid: a 1024 canvas with
// an 824 x 824 continuous-corner body (radius 185.4) centred in it. macOS 26 puts
// any icon that does not match this silhouette inside a grey tile.
//   clang -fobjc-arc -framework AppKit -framework QuartzCore shape_icon.m -o shape_icon
//   ./shape_icon <source.png> <out.png>
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  @autoreleasepool {
    NSImage* art = [[NSImage alloc] initWithContentsOfFile:@(argv[1])];
    if (art == nil) return 1;
    const CGFloat canvas = 1024, body = 824, margin = (canvas - body) / 2;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(NULL, 1024, 1024, 8, 0, space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CALayer* layer = [CALayer layer];
    layer.frame = CGRectMake(0, 0, body, body);
    layer.cornerRadius = 185.4;
    layer.cornerCurve = kCACornerCurveContinuous;
    layer.masksToBounds = YES;
    // The artwork has its own small rounded corners: overscan past them.
    CALayer* image = [CALayer layer];
    const CGFloat over = 10;
    image.frame = CGRectMake(-over, -over, body + 2 * over, body + 2 * over);
    image.contents = (__bridge id)[art CGImageForProposedRect:NULL context:nil hints:nil];
    image.contentsGravity = kCAGravityResizeAspectFill;
    image.minificationFilter = kCAFilterTrilinear;
    [layer addSublayer:image];
    CGContextTranslateCTM(ctx, margin, margin);
    [layer renderInContext:ctx];
    CGImageRef out = CGBitmapContextCreateImage(ctx);
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage:out];
    const BOOL ok = [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[2]) atomically:YES];
    CGImageRelease(out);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return ok ? 0 : 1;
  }
}
