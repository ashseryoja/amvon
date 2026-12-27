#include "CodePage.h"
#include <windows.h>

namespace amvon {
QString decodeCodePage(const QByteArray &bytes, int page)
{
    if (bytes.isEmpty()) return {};
    for (const UINT p : {UINT(page), UINT(1252)}) {
        const int n = MultiByteToWideChar(p, 0, bytes.constData(), int(bytes.size()), nullptr, 0);
        if (n <= 0) continue;
        QString s(n, QChar(0));
        MultiByteToWideChar(p, 0, bytes.constData(), int(bytes.size()), reinterpret_cast<wchar_t *>(s.data()), n);
        return s;
    }
    return QString::fromLatin1(bytes);
}
}
