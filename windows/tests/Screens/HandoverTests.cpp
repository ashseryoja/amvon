#include "Core/DayTime.h"
#include "Render/OutputNodes.h"
#include "Screens/NDI/Pace.h"
#include "Screens/Outputs/Handover.h"
#include "Tests.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QThread>
#include <QSGSimpleRectNode>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

using namespace amvon;

/// Windows that wait for their display, without a display: this class starts itself once more where nothing is seen and threads draw, and holds every frame until the next sixtieth of a second.
class HandoverTests : public QObject {
    Q_OBJECT
    static bool isInside() { return qEnvironmentVariableIsSet("AMVON_UNSEEN"); }
    static void go(int ms) { QEventLoop l; QTimer::singleShot(ms, Qt::PreciseTimer, &l, &QEventLoop::quit); l.exec(); }
    /// Shows a number, and says when it has arrived at the drawing thread.
    struct Number : QQuickItem {
        std::atomic<int> arrived{-1};
        int now = 0;
        explicit Number(QQuickItem *p) : QQuickItem(p) { setFlag(ItemHasContents); setSize({100, 100}); }
        void set(int n) { now = n; update(); }
        QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override
        {
            auto *n = static_cast<QSGSimpleRectNode *>(old); if (!n) n = new QSGSimpleRectNode;
            n->setRect(0, 0, 100, 100); n->setColor(QColor::fromHsv(now % 360, 200, 200)); arrived = now; return n;
        }
    };
    struct Always : Mover { bool move(double) override { return true; } };
    struct Slow {
        Always always; // outlives the window
        QQuickWindow window;
        Number *number;
        std::atomic<int> frames{0};
        Slow(bool isMoving, bool handsOver)
        {
            window.setGeometry(0, 0, 320, 180);
            number = new Number(window.contentItem());
            if (isMoving) Stagehand::of(&window)->shared()->add(&always);
            if (handsOver) new Handover(&window);
            connect(&window, &QQuickWindow::afterRendering, &window, [this] {
                const double step = 1.0 / 60, until = (std::floor(steadySeconds() / step) + 1) * step;
                static thread_local Pace pace; pace.until(until); ++frames;
            }, Qt::DirectConnection);
            window.show();
        }
    };
    /// How long the event loop stood still at the most, in each of some changes.
    static double held(std::vector<std::unique_ptr<Slow>> &all, int &late)
    {
        std::vector<double> l;
        for (int n = 1; n <= 24; ++n) {
            double longest = 0, last = steadySeconds(); QTimer t; t.setTimerType(Qt::PreciseTimer);
            connect(&t, &QTimer::timeout, &t, [&] { const double now = steadySeconds(); longest = std::max(longest, now - last); last = now; }); t.start(1);
            for (auto &w : all) w->number->set(n);
            go(45 + n % 5 * 3); // at another moment of the frame each time
            l.push_back(longest * 1000);
            for (auto &w : all) late += w->number->arrived != n;
        }
        std::sort(l.begin(), l.end());
        return l[l.size() / 2];
    }
private slots:
    void elsewhere_data() { QTest::addColumn<QString>("test"); for (const char *t : {"itIsDrawnAsInTheProgram", "theMainThreadDoesNotWaitForDisplays", "aStillWindowTakesAChangeAtOnce", "aBusyMainThreadLosesNothing", "windowsComeAndGoWhileTheyMove", "everything", "everything in real windows"}) QTest::newRow(t) << QString::fromLatin1(t); }
    void elsewhere()
    {
        if (isInside()) return;
        QFETCH(QString, test);
        // Real windows, drawn by Direct3D as in the program. Only on the servers, where nobody looks at the display.
        const bool isReal = test == QLatin1String("everything in real windows");
#ifdef Q_OS_WIN
        if (isReal && !qEnvironmentVariableIsSet("GITHUB_ACTIONS")) QSKIP("only on the servers, where nobody looks at the display");
#else
        if (isReal) QSKIP("only on the Windows servers, where nobody looks at the display");
#endif
        QProcess p; auto e = QProcessEnvironment::systemEnvironment();
        for (const auto &[k, v] : {std::pair("QT_QPA_PLATFORM", "offscreen"), std::pair("QT_QUICK_BACKEND", "rhi"), std::pair("QSG_RHI_BACKEND", "null"), std::pair("QSG_RENDER_LOOP", "threaded"), std::pair("AMVON_UNSEEN", "1")}) e.insert(QLatin1String(k), QLatin1String(v));
        if (isReal) { e.remove(QStringLiteral("QT_QPA_PLATFORM")); e.insert(QStringLiteral("QSG_RHI_BACKEND"), QStringLiteral("d3d11")); }
        p.setProcessEnvironment(e); p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(), test.startsWith(QLatin1String("everything")) ? QStringList{QStringLiteral("HandoverTests")} : QStringList{QStringLiteral("HandoverTests"), test});
        if (!p.waitForFinished(25000)) {
#ifdef Q_OS_WIN
            QProcess c; c.setProcessChannelMode(QProcess::MergedChannels);
            c.start(QStringLiteral("C:/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe"), {QStringLiteral("-pv"), QStringLiteral("-p"), QString::number(p.processId()), QStringLiteral("-c"), QStringLiteral(".lines -d; ~*kn 40; qd")});
            c.waitForFinished(60000); qWarning().noquote() << "STACKS" << c.errorString() << c.readAll();
#endif
            p.kill(); p.waitForFinished(5000); QFAIL(p.readAll().constData());
        }
        const auto said = p.readAll(); QVERIFY2(p.exitCode() == 0, said.constData());
        for (const auto &l : said.split('\n')) if (l.contains("SPEED") || l.contains("drawn by")) qInfo("%s", l.mid(qMax(l.indexOf("SPEED"), l.indexOf("drawn by"))).trimmed().constData());
    }
    /// Where there is no display Qt may draw by a software of its own, whose threads work differently: then all this would say nothing about the program.
    void itIsDrawnAsInTheProgram()
    {
        if (!isInside()) QSKIP("runs in a program of its own");
        Slow w(true, true); std::atomic<const char *> name{""};
        connect(&w.window, &QQuickWindow::beforeRendering, &w.window, [&] { name = QThread::currentThread()->metaObject()->className(); }, Qt::DirectConnection);
        QTRY_VERIFY(w.frames > 3); qInfo() << "drawn by" << name.load() << int(w.window.rendererInterface()->graphicsApi());
        QVERIFY(QSGRendererInterface::isApiRhiBased(w.window.rendererInterface()->graphicsApi())); QCOMPARE(QByteArray(name.load()), QByteArray("QSGRenderThread"));
    }
    void theMainThreadDoesNotWaitForDisplays()
    {
        if (!isInside()) QSKIP("runs in a program of its own");
        double with = 0, without = 0; int late = 0, ignored = 0;
        for (const bool handsOver : {false, true}) {
            std::vector<std::unique_ptr<Slow>> all; for (int i = 0; i < 3; ++i) all.push_back(std::make_unique<Slow>(true, handsOver));
            for (auto &w : all) QTRY_VERIFY(w->frames > 5);
            (handsOver ? with : without) = held(all, handsOver ? late : ignored);
            const int before = all[0]->frames; go(500); QVERIFY(all[0]->frames - before > 20); // what moves goes on
        }
        qInfo("SPEED three windows that move: a change holds the main thread for %.1f ms, by Qt alone for %.1f", with, without);
        QCOMPARE(late, 0); // nothing takes longer than two frames and a bit
        QVERIFY2(without > 14, "Qt does not wait here: the comparison says nothing");
        QVERIFY(with < without / 2);
    }
    void aStillWindowTakesAChangeAtOnce()
    {
        if (!isInside()) QSKIP("runs in a program of its own");
        Slow w(false, true); QTRY_VERIFY(w.frames > 0); go(100);
        const int before = w.frames; go(200); QCOMPARE(w.frames, before); // nothing is drawn for nothing
        for (int n = 1; n <= 10; ++n) { QElapsedTimer t; t.start(); w.number->set(n); while (w.number->arrived != n && t.elapsed() < 1000) go(1); QVERIFY2(t.elapsed() < 40, qPrintable(QString::number(t.elapsed()))); go(30); }
        w.number->set(11); w.number->set(12); QTRY_COMPARE(w.number->arrived.load(), 12);
    }
    void aBusyMainThreadLosesNothing()
    {
        if (!isInside()) QSKIP("runs in a program of its own");
        Slow w(true, true); QTRY_VERIFY(w.frames > 5);
        for (int n = 1; n <= 20; ++n) { w.number->set(n); go(1); std::this_thread::sleep_for(std::chrono::milliseconds(7 + n)); }
        const int before = w.frames; std::this_thread::sleep_for(std::chrono::milliseconds(300)); QVERIFY(w.frames - before > 10); // it moves on by itself
        QTRY_COMPARE_WITH_TIMEOUT(w.number->arrived.load(), 20, 200);
    }
    void windowsComeAndGoWhileTheyMove()
    {
        if (!isInside()) QSKIP("runs in a program of its own");
        for (int n = 0; n < 12; ++n) { Slow w(true, true); go(20 + n * 5); w.number->set(1); go(n % 4); if (n % 2) { w.window.hide(); w.number->set(2); go(10); w.window.show(); w.number->set(3); QTRY_COMPARE_WITH_TIMEOUT(w.number->arrived.load(), 3, 500); } }
    }
};
AMVON_TEST(HandoverTests)
#include "HandoverTests.moc"
