#include "Pick.h"
#include <QProcess>

// A stand-in for development on a Mac.
void amvon::pick::system::reveal(const QString &path) { QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path}); }
