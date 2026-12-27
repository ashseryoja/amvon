#include "SystemPicture.h"
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>

namespace amvon {
QImage systemPicture(const QString &path, int most)
{
    @autoreleasepool {
        CGImageSourceRef source = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path.toNSString()], nullptr);
        if (!source) return {};
        NSDictionary *how = @{(id)kCGImageSourceCreateThumbnailFromImageAlways: @YES, (id)kCGImageSourceCreateThumbnailWithTransform: @YES, (id)kCGImageSourceThumbnailMaxPixelSize: @(most)};
        CGImageRef image = CGImageSourceCreateThumbnailAtIndex(source, 0, (__bridge CFDictionaryRef)how);
        CFRelease(source);
        if (!image) return {};
        QImage o(int(CGImageGetWidth(image)), int(CGImageGetHeight(image)), QImage::Format_ARGB32_Premultiplied);
        o.fill(Qt::transparent);
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef c = CGBitmapContextCreate(o.bits(), size_t(o.width()), size_t(o.height()), 8, size_t(o.bytesPerLine()), space, uint32_t(kCGImageAlphaPremultipliedFirst) | uint32_t(kCGBitmapByteOrder32Little));
        if (c) { CGContextDrawImage(c, CGRectMake(0, 0, o.width(), o.height()), image); CGContextRelease(c); }
        CGColorSpaceRelease(space);
        CGImageRelease(image);
        return o;
    }
}
}
