#include "Shell.h"
#include <QImageReader>

namespace amvon::shell {

QImage picture(const QString &path, const QSize &size)
{
    QImageReader r(path);
    if (const QSize s = r.size(); r.canRead() && s.isValid()) {
        r.setAutoTransform(true);
        // JPEG is read smaller at once, which is many times faster.
        if (const QSize less = s.scaled(size, Qt::KeepAspectRatioByExpanding); less.width() < s.width()) r.setScaledSize(less);
        if (const QImage i = r.read(); !i.isNull()) return i;
    }
    return system::picture(path, size);
}

} // namespace amvon::shell
