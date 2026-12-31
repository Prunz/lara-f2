#import "LaraDigitArt.h"
#import "../classes/cyanide_status/SBLArchiveExtractor.h"
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <math.h>
#import <dispatch/dispatch.h>

static NSObject *digitWriterLock(void) {
    static NSObject *lock;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ lock=[NSObject new]; });
    return lock;
}

static NSFileManager *files(void) { return NSFileManager.defaultManager; }
static NSURL *root(void) {
#ifdef LDA_TEST_ROOT
    return [NSURL fileURLWithPath:NSProcessInfo.processInfo.environment[@"LDA_TEST_ROOT"] isDirectory:YES];
#else
    return [[files() URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject
            URLByAppendingPathComponent:@"ClockDigitArt-v1" isDirectory:YES];
#endif
}
static NSURL *pointerURL(void) { return [root() URLByAppendingPathComponent:@"current"]; }
static NSURL *current(void) {
    NSString *s = [NSString stringWithContentsOfURL:pointerURL() encoding:NSUTF8StringEncoding error:NULL];
    if (!s || ![[NSUUID alloc] initWithUUIDString:s]) return nil;
    return [root() URLByAppendingPathComponent:s isDirectory:YES];
}
static NSURL *art(NSURL *folder, NSInteger d) {
    if (!folder || d < 0 || d > 9) return nil;
    for (NSString *ext in @[@"png",@"gif"]) {
        NSURL *u = [folder URLByAppendingPathComponent:[NSString stringWithFormat:@"%ld.%@",(long)d,ext]];
        if ([files() fileExistsAtPath:u.path]) return u;
    }
    return nil;
}
NSURL *LDACustomURL(NSInteger d) { return art(current(), d); }
NSURL *LDADefaultURL(NSInteger d, BOOL animated) {
    if (d < 0 || d > 9) return nil;
    NSString *name = [NSString stringWithFormat:@"fc_anime_%@_%ld", animated ? @"a" : @"s", (long)d];
    for (NSString *path in @[@"", @"Resources/FlexClock", @"FlexClock"]) {
        NSURL *url = [NSBundle.mainBundle URLForResource:name withExtension:@"gif" subdirectory:path];
        if (url) return url;
    }
    return nil;
}

static BOOL validSize(NSURL *url, NSUInteger limit) {
    NSNumber *size = nil;
    return [url getResourceValue:&size forKey:NSURLFileSizeKey error:NULL] &&
           size.unsignedLongLongValue > 0 && size.unsignedLongLongValue <= limit;
}

// Fit, never crop. The original clock uses zero's aspect for all six positions.
static CGImageRef fitted(CGImageSourceRef src, size_t index, BOOL moving) CF_RETURNS_RETAINED {
    size_t w = moving ? 90 : 135, h = moving ? 200 : 300;
    NSDictionary *opt = @{(__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways:@YES,
                          (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform:@YES,
                          (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize:@(h)};
    CGImageRef frame = CGImageSourceCreateThumbnailAtIndex(src,index,(__bridge CFDictionaryRef)opt);
    if (!frame) return NULL;
    CGFloat iw=CGImageGetWidth(frame), ih=CGImageGetHeight(frame);
    CGColorSpaceRef cs=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx=CGBitmapContextCreate(NULL,w,h,8,0,cs,kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    CGImageRef result=NULL;
    if (ctx && iw>0 && ih>0) {
        CGFloat scale=MIN(w/iw,h/ih);
        CGFloat fw=MAX(1,round(iw*scale)), fh=MAX(1,round(ih*scale));
        CGContextClearRect(ctx,CGRectMake(0,0,w,h));
        CGContextSetInterpolationQuality(ctx,kCGInterpolationHigh);
        CGContextDrawImage(ctx,CGRectMake(floor((w-fw)/2),floor((h-fh)/2),fw,fh),frame);
        result=CGBitmapContextCreateImage(ctx);
    }
    if (ctx) CGContextRelease(ctx);
    CGImageRelease(frame);
    return result;
}
static NSString *normalize(NSURL *input, NSURL *folder, NSInteger d) {
    if (!validSize(input, 8*1024*1024)) return @"Choose a nonempty file up to 8 MiB.";
    CGImageSourceRef src=CGImageSourceCreateWithURL((__bridge CFURLRef)input,NULL);
    if (!src) return @"The file could not be opened as an image.";
    CGImageDestinationRef dest=NULL;
    @try {
        NSString *type=(__bridge NSString *)CGImageSourceGetType(src);
        if (!type || ![@[@"public.png",@"public.jpeg",@"public.heic",@"public.heif",@"com.compuserve.gif"] containsObject:type])
            return @"Use a PNG, JPEG, HEIC or GIF.";
        BOOL gif=[type isEqualToString:@"com.compuserve.gif"];
        size_t n=gif ? CGImageSourceGetCount(src) : 1;
        if (CGImageSourceGetStatus(src)!=kCGImageStatusComplete) return @"The image file is incomplete.";
        if (!CGImageSourceGetCount(src) || n>128) return @"Use a GIF with 1 to 128 frames.";
        BOOL moving=n>1;
        NSString *ext=moving ? @"gif" : @"png";
        NSURL *output=[folder URLByAppendingPathComponent:[NSString stringWithFormat:@"%ld.%@",(long)d,ext]];
        dest=CGImageDestinationCreateWithURL((__bridge CFURLRef)output,
              moving ? CFSTR("com.compuserve.gif") : CFSTR("public.png"), n, NULL);
        if (!dest) return @"Could not create the output image.";
        NSString *key=(__bridge NSString *)kCGImagePropertyGIFDictionary;
        if (moving) {
            NSDictionary *loop=@{key:@{(__bridge NSString *)kCGImagePropertyGIFLoopCount:@0}};
            CGImageDestinationSetProperties(dest,(__bridge CFDictionaryRef)loop);
        }
        unsigned long long pixels=0;
        for (size_t i=0;i<n;i++) @autoreleasepool {
            NSDictionary *p=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src,i,NULL));
            NSUInteger w=[p[(__bridge NSString *)kCGImagePropertyPixelWidth] unsignedIntegerValue];
            NSUInteger h=[p[(__bridge NSString *)kCGImagePropertyPixelHeight] unsignedIntegerValue];
            if (!w || !h || w>8192 || h>8192 || (pixels+=w*h)>64000000)
                return @"Reduce the image size or number of frames.";
            CGImageRef frame=fitted(src,i,moving);
            if (!frame) return @"Could not decode every image frame.";
            if (CGImageSourceGetStatusAtIndex(src,i)!=kCGImageStatusComplete) {
                CGImageRelease(frame);
                return @"An image frame is incomplete.";
            }
            NSDictionary *options=nil;
            if (moving) {
                NSDictionary *g=p[key];
                double delay=[g[(__bridge NSString *)kCGImagePropertyGIFUnclampedDelayTime] doubleValue];
                if (!(delay>0)) delay=[g[(__bridge NSString *)kCGImagePropertyGIFDelayTime] doubleValue];
                if (!isfinite(delay) || delay<0.02) delay=0.1;
                options=@{key:@{(__bridge NSString *)kCGImagePropertyGIFDelayTime:@(MIN(delay,10.0))}};
            }
            CGImageDestinationAddImage(dest,frame,(__bridge CFDictionaryRef)options);
            CGImageRelease(frame);
        }
        if (!CGImageDestinationFinalize(dest)) return @"Could not finish saving this image.";
        CFRelease(dest); dest=NULL;
        CGImageSourceRef check=CGImageSourceCreateWithURL((__bridge CFURLRef)output,NULL);
        BOOL ok=check && CGImageSourceGetCount(check)==n && CGImageSourceGetStatus(check)==kCGImageStatusComplete;
        if (check) CFRelease(check);
        return ok ? nil : @"The saved artwork could not be verified.";
    } @finally {
        if (dest) CFRelease(dest);
        CFRelease(src);
    }
}

// Only ten flat numeric names, optionally inside one enclosing directory.
// ZIP entries are unpacked by the project's bounded, path-checked extractor.
static NSString *readPack(NSURL *archive, NSURL *temp, NSMutableDictionary<NSNumber *,NSURL *> *input) {
    if (![archive.pathExtension.lowercaseString isEqualToString:@"zip"]) return @"Select a ZIP archive.";
    if (!validSize(archive,32*1024*1024)) return @"Choose a ZIP up to 32 MiB.";
    NSError *err=nil;
    if (!SBLExtractArchiveToDirectory(archive,temp.path,&err))
        return err.localizedDescription ?: @"Could not extract the ZIP.";
    NSArray *keys=@[NSURLIsDirectoryKey,NSURLIsRegularFileKey,NSURLIsSymbolicLinkKey];
    __block BOOL failed=NO;
    NSDirectoryEnumerator *walk=[files() enumeratorAtURL:temp includingPropertiesForKeys:keys
        options:NSDirectoryEnumerationSkipsHiddenFiles errorHandler:^BOOL(NSURL *u, NSError *e) {
            failed=YES; return NO;
        }];
    NSString *parent=nil;
    for (NSURL *u in walk) {
        NSDictionary *attrs=[u resourceValuesForKeys:keys error:NULL];
        if (!attrs || [attrs[NSURLIsSymbolicLinkKey] boolValue]) return @"Unsupported ZIP entry.";
        if ([u.pathComponents containsObject:@"__MACOSX"]) {
            if ([attrs[NSURLIsDirectoryKey] boolValue]) [walk skipDescendants];
            continue;
        }
        if ([attrs[NSURLIsDirectoryKey] boolValue]) continue;
        if (![attrs[NSURLIsRegularFileKey] boolValue]) return @"Images must be regular files.";
        NSString *dir=u.URLByDeletingLastPathComponent.path;
        if ((parent && ![parent isEqualToString:dir]) ||
            u.pathComponents.count>temp.pathComponents.count+2)
            return @"Keep all digits together at the ZIP root or in one folder.";
        parent=dir;
        NSString *stem=u.lastPathComponent.stringByDeletingPathExtension;
        if (stem.length!=1 || [stem characterAtIndex:0]<'0' || [stem characterAtIndex:0]>'9' ||
            ![@[@"png",@"gif",@"jpg",@"jpeg",@"heic",@"heif"] containsObject:u.pathExtension.lowercaseString])
            return [NSString stringWithFormat:@"Unexpected file %@. Name images 0 through 9.",u.lastPathComponent];
        NSNumber *key=@(stem.integerValue);
        if (input[key]) return [NSString stringWithFormat:@"Digit %@ occurs twice.",key];
        input[key]=u;
    }
    if (failed || !walk) return @"Could not read the whole ZIP.";
    if (input.count!=10) return @"Include one file for each digit from 0 to 9.";
    return nil;
}

// Publish one complete directory at a time. Failed changes preserve the old set.
// Keep the previous generation until the next edit for readers finishing a load.
static NSString *commit(NSDictionary<NSNumber *,NSURL *> *input, NSInteger reset) {
    NSURL *base=root();
    if (!base) return @"Application Support is unavailable.";
    NSURL *previous=current();
    NSString *token=NSUUID.UUID.UUIDString;
    NSURL *next=[base URLByAppendingPathComponent:token isDirectory:YES];
    NSError *err=nil;
    if (![files() createDirectoryAtURL:next withIntermediateDirectories:YES attributes:nil error:&err])
        return err.localizedDescription ?: @"Could not create the artwork folder.";
    BOOL published=NO;
    @try {
        for (NSInteger d=0;d<10;d++) {
            if (reset==-1 || reset==d) continue;
            NSURL *src=input[@(d)];
            if (src) {
                NSString *problem=normalize(src,next,d);
                if (problem) return [NSString stringWithFormat:@"Digit %ld — %@",(long)d,problem];
            } else {
                NSURL *old=art(previous,d);
                if (old && ![files() copyItemAtURL:old toURL:[next URLByAppendingPathComponent:old.lastPathComponent] error:&err])
                    return err.localizedDescription ?: @"Could not preserve an existing digit.";
            }
        }
        if (![token writeToURL:pointerURL() atomically:YES encoding:NSUTF8StringEncoding error:&err])
            return err.localizedDescription ?: @"Could not publish the changes.";
        published=YES;
        for (NSURL *u in [files() contentsOfDirectoryAtURL:base includingPropertiesForKeys:nil options:0 error:NULL]) {
            NSString *name=u.lastPathComponent;
            if ([[NSUUID alloc] initWithUUIDString:name] && ![name isEqual:token] &&
                ![name isEqual:previous.lastPathComponent]) [files() removeItemAtURL:u error:NULL];
        }
        return nil;
    } @finally {
        if (!published) [files() removeItemAtURL:next error:NULL];
    }
}
NSString *LDAImportFile(NSURL *url, NSInteger digit) {
    if (digit < -1 || digit > 9 || !url.isFileURL) return @"Choose a digit or ZIP from Files.";
    @synchronized (digitWriterLock()) {
        BOOL access=[url startAccessingSecurityScopedResource];
        NSURL *temp=[[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES] URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
        @try {
            NSMutableDictionary *input=[NSMutableDictionary dictionary];
            if (digit==-1) {
                NSString *problem=readPack(url,temp,input);
                if (problem) return problem;
            } else input[@(digit)]=url;
            return commit(input, -2);
        } @finally {
            [files() removeItemAtURL:temp error:NULL];
            if (access) [url stopAccessingSecurityScopedResource];
        }
    }
}
NSString *LDAReset(NSInteger digit) {
    if (digit < -1 || digit > 9) return @"Invalid digit.";
    @synchronized (digitWriterLock()) { return commit(@{},digit); }
}
