#include "Shell.h"
#include <QProcess>

// A stand-in for development on a Mac.
namespace amvon::shell::system {
void beep() {}
QImage picture(const QString &, const QSize &) { return {}; }
void reveal(const QString &path) { QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path}); }
}
