#pragma once
#include <QImage>

namespace amvon::shell {
/// A small picture of a file: of a photo or a frame of a film. Null if there is none. For any thread.
QImage picture(const QString &path, const QSize &size);

namespace system { QImage picture(const QString &path, const QSize &size); }
} // namespace amvon::shell
