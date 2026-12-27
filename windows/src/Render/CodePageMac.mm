#include "CodePage.h"
#include <CoreFoundation/CoreFoundation.h>

namespace amvon {
QString decodeCodePage(const QByteArray &bytes, int page)
{
    for (const int p : {page, 1252}) {
        const auto e = p >= 10000 ? CFStringEncoding(p - 10000) : CFStringConvertWindowsCodepageToEncoding(UInt32(p));
        if (e == kCFStringEncodingInvalidId) continue;
        if (const auto s = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(bytes.constData()), bytes.size(), e, false)) { const auto r = QString::fromCFString(s); CFRelease(s); return r; }
    }
    return QString::fromLatin1(bytes);
}
}
