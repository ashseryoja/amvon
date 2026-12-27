#include "Shell.h"
#include <QProcess>

// A stand-in for development on a Mac.
namespace amvon::shell::system {
void beep() {}
void reveal(const QString &path) { QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path}); }
}
