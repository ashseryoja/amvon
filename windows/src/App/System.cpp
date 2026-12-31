#include "System.h"
#include "TrayIcon.h"
#include <QtGlobal>

#ifndef Q_OS_WIN
namespace amvon::platform {
void prepare() {}
void keepProblems(const QString &) {}
void dress(QQuickWindow *) {}
void frame(QQuickWindow *) {}
void systemMenu(QQuickWindow *) {}
void allowOthersToFront() {}
std::unique_ptr<TrayIcon> makeTrayIcon(const QString &) { return nullptr; }
} // namespace amvon::platform
#endif
