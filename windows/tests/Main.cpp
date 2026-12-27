#include "Tests.h"
#include <QGuiApplication>
#include <QSettings>
#include <cstdio>

QList<amvon::tests::Entry> &amvon::tests::all() { static QList<Entry> l; return l; }

int main(int argc, char **argv)
{
#ifdef Q_OS_MACOS
    qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
#endif
    qputenv("AMVON_SILENT", "1");
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Amvon"));
    app.setApplicationName(QStringLiteral("AmvonTests"));
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QStringList rest = app.arguments();
    QString only;
    if (rest.size() > 1 && !rest[1].startsWith(u'-')) only = rest.takeAt(1);
    int failed = 0, ran = 0;
    for (const auto &e : amvon::tests::all()) {
        if (!only.isEmpty() && only != QLatin1String(e.name)) continue;
        ++ran;
        const std::unique_ptr<QObject> t(e.make());
        failed += QTest::qExec(t.get(), rest);
    }
    std::printf("%s: %d classes, %d failed\n", failed ? "FAILED" : "PASSED", ran, failed);
    return failed || !ran ? 1 : 0;
}
