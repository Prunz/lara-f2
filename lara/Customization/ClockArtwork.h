#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

// Returns a retained image. Hue/saturation follow the chosen color; source
// luminosity and alpha remain intact. The caller must release the result.
CGImageRef LaraClockTintImage(CGImageRef image, double red, double green, double blue);

NSData *LaraClockPNG(CGImageRef original, NSArray<NSNumber *> *tint);

// Each entry is a PNG. Repeated entries share their bytes.
NSArray<NSData *> *LaraClockFrames(NSURL *url, BOOL animated, BOOL custom,
                                  NSArray<NSNumber *> *tint, double *aspect,
                                  double *duration, NSString **problem);
NSData *LaraClockPeriodImage(BOOL pm);
