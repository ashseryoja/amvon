#include "Tests.h"
#include <QGuiApplication>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QtTest/private/qtestlog_p.h>
#include <QtTest/private/qtestresult_p.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

QList<amvon::tests::Entry> &amvon::tests::all() { static QList<Entry> l; return l; }

#ifdef Q_OS_WIN
namespace {
void print(const QString &report)
{
    if (QFile f(report); f.open(QIODevice::ReadOnly)) { const QByteArray text = f.readAll(); std::fwrite(text.constData(), 1, size_t(text.size()), stdout); }
    std::fflush(stdout);
}
/// A test that hangs would take its whole report with it: after a minute and a half without a new line the report is printed and the program ends.
struct Watch {
    std::mutex lock;
    QString report;
    std::atomic<bool> over = false;
    std::thread thread{[this] {
        QString last; qint64 size = -1; int quiet = 0;
        while (!over) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            const std::scoped_lock l(lock);
            const qint64 now = QFileInfo(report).size();
            quiet = report == last && now == size ? quiet + 1 : 0;
            last = report; size = now;
            if (quiet > 450) { print(report); std::printf("FAIL!  : the test after the last line above hangs\n"); std::fflush(stdout); std::_Exit(1); }
        }
    }};
    void now(const QString &r) { const std::scoped_lock l(lock); report = r; }
    ~Watch() { over = true; thread.join(); }
};
} // namespace
#endif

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
#ifdef Q_OS_WIN
    Watch watch;
#endif
    for (const auto &e : amvon::tests::all()) {
        if (!only.isEmpty() && only != QLatin1String(e.name)) continue;
        ++ran;
        // A class that skips itself in initTestCase leaves this set, and Qt then passes over every test of the classes after it without a word.
        QTestResult::setSkipCurrentTest(false);
        const std::unique_ptr<QObject> t(e.make());
#ifdef Q_OS_WIN
        // Without a console Qt keeps its report to itself.
        const QString report = settings.filePath(QLatin1String(e.name) + QStringLiteral(".txt"));
        watch.now(report);
        failed += QTest::qExec(t.get(), rest + QStringList{QStringLiteral("-o"), report + QStringLiteral(",txt")});
        print(report);
#else
        failed += QTest::qExec(t.get(), rest);
#endif
        if (QTestLog::totalCount() == 0) { ++failed; std::printf("FAIL!  : %s ran no test at all\n", e.name); }
    }
    std::printf("%s: %d classes, %d failed\n", failed ? "FAILED" : "PASSED", ran, failed);
    std::fflush(stdout);
    // Whatever happens while the program goes away, it cannot turn a failure into a success.
    if (failed || !ran) std::_Exit(1);
    return 0;
}
