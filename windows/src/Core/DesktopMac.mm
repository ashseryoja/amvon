#include "Desktop.h"
#include <QProcess>

// A stand-in for development on a Mac.
namespace amvon::desktop::system {
void beep() {}
void reveal(const QStringList &paths) { QProcess::startDetached(QStringLiteral("/usr/bin/open"), QStringList{QStringLiteral("-R")} + paths); }
}
