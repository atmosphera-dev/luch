#import <AppKit/AppKit.h>

#include "bundleiconprovider.h"

#include <QFileInfo>
#include <QImage>
#include <QUrl>

namespace Luch {

namespace {

QImage renderIcon(NSImage *icon, const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return {};
    NSRect bounds = NSMakeRect(0, 0, size.width(), size.height());
    CGImageRef iconImage = [icon CGImageForProposedRect:&bounds context:nil hints:nil];
    if (!iconImage)
        return {};

    image.fill(Qt::transparent);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(
        image.bits(), size.width(), size.height(), 8, image.bytesPerLine(),
        colorSpace, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    CGColorSpaceRelease(colorSpace);
    if (!context)
        return {};
    CGContextDrawImage(context, CGRectMake(0, 0, size.width(), size.height()), iconImage);
    CGContextRelease(context);
    return image;
}

} // namespace

BundleIconProvider::BundleIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage BundleIconProvider::requestImage(const QString &id, QSize *size,
                                       const QSize &requestedSize)
{
    const QFileInfo file(QUrl::fromPercentEncoding(id.toUtf8()));
    QImage image;
    if (file.isAbsolute() && file.exists()) {
        @autoreleasepool {
            NSImage *icon = [NSWorkspace.sharedWorkspace iconForFile:file.filePath().toNSString()];
            image = renderIcon(icon, requestedSize.isEmpty() ? QSize(128, 128) : requestedSize);
        }
    }
    if (size)
        *size = image.size();
    return image;
}

} // namespace Luch
