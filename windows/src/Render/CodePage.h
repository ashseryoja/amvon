#pragma once
#include <QByteArray>
#include <QString>

namespace amvon {
/// Text in one of the old code pages of Windows (1251, 932, …) or of the Mac (10000 and up). Unknown pages are read as 1252. The system knows them all.
QString decodeCodePage(const QByteArray &bytes, int page);
}
