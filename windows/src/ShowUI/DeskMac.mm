#include "Desk.h"
#include <QProcess>

// A stand-in for development on a Mac.
namespace amvon::desk::system {
void beep() {}
void reveal(const QStringList &paths) { QProcess::startDetached(QStringLiteral("/usr/bin/open"), QStringList{QStringLiteral("-R")} + paths); }
}
