#include "System.h"
#include <QtGlobal>

#ifndef Q_OS_WIN
namespace amvon::platform {
void prepare() {}
void keepProblems(const QString &) {}
void dress(QQuickWindow *) {}
void frame(QQuickWindow *) {}
void systemMenu(QQuickWindow *) {}
void allowOthersToFront() {}
} // namespace amvon::platform
#endif
