#include "Documents.h"
#include <CoreGraphics/CoreGraphics.h>
#include <QFileInfo>
#include <QUrl>
#include <cmath>

namespace amvon {

namespace {
/// Stands in for the system of Windows during development.
struct Quartz : PdfPages {
    CGPDFDocumentRef doc = nullptr;
    ~Quartz() override { CGPDFDocumentRelease(doc); }
    int count() const override { return int(CGPDFDocumentGetNumberOfPages(doc)); }
    QImage page(int i, double longest) override
    {
        const CGPDFPageRef p = CGPDFDocumentGetPage(doc, size_t(i) + 1);
        if (!p) return {};
        const CGRect b = CGPDFPageGetBoxRect(p, kCGPDFCropBox);
        const int turn = ((CGPDFPageGetRotationAngle(p) % 360) + 360) % 360;
        const double w = turn % 180 ? b.size.height : b.size.width, h = turn % 180 ? b.size.width : b.size.height;
        if (!(w > 0) || !(h > 0) || !std::isfinite(w) || !std::isfinite(h)) return {};
        const double k = std::min(longest / std::max(w, h), 8.0);
        QImage image(qMax(1, qRound(w * k)), qMax(1, qRound(h * k)), QImage::Format_ARGB32_Premultiplied);
        if (image.isNull()) return {};
        image.fill(Qt::white);
        const CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        const CGContextRef c = CGBitmapContextCreate(image.bits(), size_t(image.width()), size_t(image.height()), 8, size_t(image.bytesPerLine()), space, uint32_t(kCGImageAlphaPremultipliedFirst) | uint32_t(kCGBitmapByteOrder32Little));
        CGColorSpaceRelease(space);
        if (!c) return {};
        CGContextScaleCTM(c, k, k);
        CGContextConcatCTM(c, CGPDFPageGetDrawingTransform(p, kCGPDFCropBox, CGRectMake(0, 0, w, h), 0, true));
        CGContextClipToRect(c, b);
        CGContextDrawPDFPage(c, p);
        CGContextRelease(c);
        return image;
    }
};
}
std::unique_ptr<PdfPages> PdfPages::open(const QString &path)
{
    const CFURLRef u = QUrl::fromLocalFile(path).toCFURL();
    auto q = std::make_unique<Quartz>();
    q->doc = CGPDFDocumentCreateWithURL(u);
    CFRelease(u);
    const QString name = QFileInfo(path).fileName();
    if (!q->doc) throw Failure(Failure::Kind::Unreadable, name);
    if (!CGPDFDocumentIsUnlocked(q->doc) && !CGPDFDocumentUnlockWithPassword(q->doc, "")) throw Failure(Failure::Kind::Locked, name);
    return q;
}

} // namespace amvon
