#import "ClockArtwork.h"
#import "ClockPresentation.h"
#import <ImageIO/ImageIO.h>
#import <UIKit/UIKit.h>
#import <math.h>

CGImageRef LaraClockTintImage(CGImageRef image, double red, double green, double blue) {
    if (!image || !isfinite(red) || !isfinite(green) || !isfinite(blue) ||
        red < 0 || red > 1 || green < 0 || green > 1 || blue < 0 || blue > 1) return NULL;
    size_t width = CGImageGetWidth(image), height = CGImageGetHeight(image);
    if (!width || !height || width > 4096 || height > 4096) return NULL;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(NULL, width, height, 8, width * 4,
        space, (CGBitmapInfo)(kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast));
    CGColorSpaceRelease(space);
    if (!context) return NULL;
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
    unsigned char *pixels = CGBitmapContextGetData(context);
    // Nonseparable Color blend (SetLum + ClipColor), as used by Core Graphics.
    // Working on unpremultiplied RGB and restoring the original alpha avoids
    // turning translucent artwork edges into an opaque colored rectangle.
    const double tintLuminosity = .30 * red + .59 * green + .11 * blue;
    for (size_t i = 0; i < width * height; i++) {
        unsigned char *p = pixels + i * 4;
        if (!p[3]) { p[0] = p[1] = p[2] = 0; continue; }
        double alphaByte = p[3];
        double luminosity = .30 * fmin(1, p[0] / alphaByte) +
                            .59 * fmin(1, p[1] / alphaByte) +
                            .11 * fmin(1, p[2] / alphaByte);
        double shift = luminosity - tintLuminosity;
        double color[3] = { red + shift, green + shift, blue + shift };
        double minimum = fmin(color[0], fmin(color[1], color[2]));
        double maximum = fmax(color[0], fmax(color[1], color[2]));
        if (minimum < 0 && luminosity > minimum)
            for (unsigned c = 0; c < 3; c++) color[c] = luminosity + (color[c] - luminosity) * luminosity / (luminosity - minimum);
        if (maximum > 1 && maximum > luminosity)
            for (unsigned c = 0; c < 3; c++) color[c] = luminosity + (color[c] - luminosity) * (1 - luminosity) / (maximum - luminosity);
        for (unsigned c = 0; c < 3; c++) p[c] = (unsigned char)llround(fmax(0, fmin(1, color[c])) * alphaByte);
    }
    CGImageRef output = CGBitmapContextCreateImage(context);
    CGContextRelease(context);
    return output;
}

NSData *LaraClockPNG(CGImageRef original, NSArray<NSNumber *> *tint) {
    if (!original) return nil;
    CGImageRef image = tint ? LaraClockTintImage(original, tint[0].doubleValue,
                                                tint[1].doubleValue, tint[2].doubleValue)
                            : CGImageRetain(original);
    if (!image) return nil;
    NSMutableData *png = [NSMutableData data];
    CGImageDestinationRef dest = CGImageDestinationCreateWithData(
        (__bridge CFMutableDataRef)png, CFSTR("public.png"), 1, NULL);
    if (dest) CGImageDestinationAddImage(dest, image, NULL);
    CGImageRelease(image);
    if (!dest) return nil;
    BOOL ok = CGImageDestinationFinalize(dest);
    CFRelease(dest);
    return ok && png.length && png.length <= 4 * 1024 * 1024 ? png : nil;
}

NSArray<NSData *> *LaraClockFrames(NSURL *url, BOOL animated, BOOL custom,
                                  NSArray<NSNumber *> *tint, double *aspect,
                                  double *duration, NSString **problem) {
    CGImageSourceRef source = url ? CGImageSourceCreateWithURL((__bridge CFURLRef)url, NULL) : NULL;
    if (!source) {
        *problem = @"artwork missing or unreadable";
        return nil;
    }
    @try {
        size_t count = CGImageSourceGetCount(source);
        if (CGImageSourceGetStatus(source) != kCGImageStatusComplete ||
            !count || count > LaraClockMaxFrames) {
            *problem = @"incomplete image or unsupported frame count";
            return nil;
        }
        if (!animated) count = 1;
        unsigned delays[LaraClockMaxFrames];
        for (size_t i = 0; i < count; ++i) {
            NSDictionary *props = CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source, i, NULL));
            NSDictionary *gif = props[(__bridge NSString *)kCGImagePropertyGIFDictionary];
            double seconds = [gif[(__bridge NSString *)kCGImagePropertyGIFUnclampedDelayTime] doubleValue];
            if (!(seconds > 0)) seconds = [gif[(__bridge NSString *)kCGImagePropertyGIFDelayTime] doubleValue];
            if (!isfinite(seconds) || seconds < 0.02) seconds = 0.1;
            delays[i] = (unsigned)llround(fmin(10, seconds) * 1000);
        }
        LaraClockTimeline plan = LaraClockPlan(delays, (unsigned)count, custom);
        *duration = plan.durationMS / 1000.0;
        NSMutableArray<NSData *> *frames = [NSMutableArray arrayWithCapacity:plan.slots];
        for (unsigned i = 0; i < plan.slots; ++i) @autoreleasepool {
            unsigned index = plan.index[i];
            if (i && index == plan.index[i-1]) {
                [frames addObject:frames.lastObject];
                continue;
            }
            CGImageRef cg = CGImageSourceCreateImageAtIndex(source, index, NULL);
            if (!cg || CGImageSourceGetStatusAtIndex(source, index) != kCGImageStatusComplete) {
                if (cg) CGImageRelease(cg);
                *problem = [NSString stringWithFormat:@"cannot decode frame %u", index + 1];
                return nil;
            }
            if (!i) *aspect = (double)CGImageGetWidth(cg) / fmax(1, CGImageGetHeight(cg));
            NSData *png = LaraClockPNG(cg, tint);
            CGImageRelease(cg);
            if (!png) {
                *problem = [NSString stringWithFormat:@"cannot prepare frame %u", index + 1];
                return nil;
            }
            [frames addObject:png];
        }
        return frames;
    } @finally {
        CFRelease(source);
    }
}

NSData *LaraClockPeriodImage(BOOL pm) {
    // Same transparent canvas proportions as the digits. A fine outline keeps
    // the small suffix readable on both light and dark wallpapers.
    UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat defaultFormat];
    format.scale = 1;
    CGSize size = CGSizeMake(135, 300);
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithSize:size format:format];
    return [renderer PNGDataWithActions:^(UIGraphicsImageRendererContext *context) {
        NSString *label = pm ? @"PM" : @"AM";
        NSDictionary *style = @{
            NSFontAttributeName: [UIFont boldSystemFontOfSize:78],
            NSForegroundColorAttributeName: UIColor.whiteColor,
            NSStrokeColorAttributeName: [UIColor colorWithWhite:0 alpha:0.75],
            NSStrokeWidthAttributeName: @(-3)
        };
        CGSize text = [label sizeWithAttributes:style];
        [label drawAtPoint:CGPointMake((size.width-text.width)/2, (size.height-text.height)/2)
            withAttributes:style];
    }];
}
