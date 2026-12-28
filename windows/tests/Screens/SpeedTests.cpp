#include "../Render/Bench.h"
#include "Screens/NDI/SignalOutput.h"
#include "Screens/Outputs/OutputWindow.h"
#include "Screens/Outputs/SystemDisplays.h"
#include <QEventLoop>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSGImageNode>
#include <algorithm>
#include <atomic>
#include <thread>

using namespace amvon;
using namespace amvon::tests;

/// How long the main thread is held while outputs work. Real numbers come from an optimised build: AMVON_RELEASE=1. Start it alone.
class SpeedTests : public QObject {
    Q_OBJECT
    /// Somebody who asks the main thread all the time and notes how long each answer takes.
    struct Hold {
        std::atomic<bool> isOver{false};
        std::atomic<double> longest{0};
        std::atomic<int> over8{0}, over16{0};
        QObject ear;
        std::thread asker;
        Hold() : asker([this] {
            while (!isOver) {
                std::atomic<bool> isHeard{false};
                const double asked = steadySeconds();
                QMetaObject::invokeMethod(&ear, [&isHeard] { isHeard = true; }, Qt::QueuedConnection);
                while (!isHeard && !isOver) std::this_thread::sleep_for(std::chrono::microseconds(100));
                const double took = (steadySeconds() - asked) * 1000;
                longest = std::max(longest.load(), took); over8 += took > 8; over16 += took > 16;
                std::this_thread::sleep_for(std::chrono::microseconds(300));
            }
        }) {}
        double most() { return longest; }
        ~Hold() { isOver = true; asker.join(); QCoreApplication::removePostedEvents(&ear); }
    };
    static void go(int ms) { QEventLoop l; QTimer::singleShot(ms, &l, &QEventLoop::quit); l.exec(); }
    /// Stands in for a video of 1080p at 30 frames per second: a new picture each time, brought to the graphics chip by the drawing thread.
    struct Film : MediaSurfaceProvider {
        class Item : public QQuickItem {
        public:
            explicit Item(QQuickItem *p) : QQuickItem(p) { setFlag(ItemHasContents); for (int i = 0; i < 4; ++i) { QImage m(1920, 1080, QImage::Format_RGB32); m.fill(QColor::fromHsv(i * 90, 200, 120)); frames.append(m); } clock.setTimerType(Qt::PreciseTimer); QObject::connect(&clock, &QTimer::timeout, this, [this] { ++n; update(); }); clock.start(33); }
            QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override
            {
                auto *node = static_cast<QSGImageNode *>(old); if (!node) { node = window()->createImageNode(); node->setOwnsTexture(true); }
                node->setTexture(window()->createTextureFromImage(frames[n % 4])); node->setRect(boundingRect()); return node;
            }
            QList<QImage> frames; QTimer clock; int n = 0;
        };
        QQuickItem *makeItem(const LiveMedia &, QQuickItem *p) override { return new Item(p); }
        QQuickItem *makeInputItem(const QUuid &, QQuickItem *) override { return nullptr; }
    };
    static ProSlide verse(int n)
    {
        auto e = textBox(QStringLiteral("Main"), words(QStringLiteral("Verse %1 has two lines of words\nand this is the second of them").arg(n), QStringLiteral("Helvetica-Bold"), 96), {80, 300, 1760, 480});
        e.setTextShadowEnabled(true);
        return makeSlide({e, textBox(QStringLiteral("Small"), words(QStringLiteral("A line below it, number %1").arg(n), QStringLiteral("Helvetica"), 48), {80, 860, 1760, 120})});
    }
    static bool isServer() { return qEnvironmentVariableIsSet("GITHUB_ACTIONS"); }
    /// Says it in the log and, on the servers, on the page of the run, where tests that pass say nothing otherwise.
    static void tell(const QString &s)
    {
        qInfo("SPEED %s", qPrintable(s));
        if (QFile f(qEnvironmentVariable("GITHUB_STEP_SUMMARY")); isServer() && !f.fileName().isEmpty() && f.open(QIODevice::Append)) f.write("- " + s.toUtf8() + "\n");
    }
    static double middle(std::vector<double> l) { std::sort(l.begin(), l.end()); return l.empty() ? 0 : l[l.size() / 2]; }
private slots:
    void aSlideChangesUnderAVideo_data() { QTest::addColumn<int>("outputs"); QTest::newRow("one output") << 1; QTest::newRow("three outputs") << 3; }
    void aSlideChangesUnderAVideo()
    {
        QFETCH(int, outputs);
        if (isServer() && !qEnvironmentVariableIsSet("AMVON_SPEED")) QSKIP("measured by itself, after the other tests");
        Film film; Place p; p.context.mediaSurfaces = &film; auto &live = p.live;
        live.setSlideTransition({Transition::Kind::Dissolve, 0.5});
        struct Out { std::atomic<int> drawn{0}; std::unique_ptr<SignalCanvas> canvas; OutputSurface *surface = nullptr; };
        std::vector<std::unique_ptr<Out>> outs;
        OutputPlan::Item i; i.key = {p.screen(), 0}; i.size = {1920, 1080};
        for (int k = 0; k < outputs; ++k) {
            auto o = std::make_unique<Out>(); auto *x = o.get();
            o->canvas = std::make_unique<SignalCanvas>(QSize(1920, 1080), NDISignal::Alpha::None, [x](const auto &) { ++x->drawn; });
            QObject::connect(o->canvas.get(), &SignalCanvas::ready, o->canvas.get(), [x, i] { x->surface = new OutputSurface(i, x->canvas->root()); x->surface->setSize({1920, 1080}); x->surface->refresh(); });
            outs.push_back(std::move(o));
        }
        for (const auto &o : outs) QTRY_VERIFY(o->canvas->isReady());
        live.setMedia(LiveMedia{MediaItem(), QUuid::createUuid()}); LiveSlide first; first.cueID = QStringLiteral("0"); first.slide = verse(0); live.setSlide(first);
        // The pace of a display of 60 Hz.
        std::atomic<bool> isOver{false};
        std::thread pace([&] { const double begin = steadySeconds(); for (int n = 0; !isOver; ++n) { std::this_thread::sleep_for(std::chrono::duration<double>(std::max(0.0, begin + n / 60.0 - steadySeconds()))); for (const auto &o : outs) o->canvas->want(begin + (n + 1) / 60.0, false); } });
        go(600);
        std::vector<double> changes; int least = 1000; double quiet = 0;
        { Hold h; go(700); quiet = h.most(); }
        for (int n = 1; n <= 10; ++n) {
            int before = 1 << 30; for (const auto &o : outs) before = std::min(before, int(o->drawn));
            const int start = outs[0]->drawn; Hold h; QElapsedTimer own; own.start();
            LiveSlide l; l.cueID = QString::number(n); l.slide = verse(n); live.setSlide(l); const double set = double(own.nsecsElapsed()) / 1e6;
            go(600); changes.push_back(std::max(h.most(), set)); least = std::min(least, outs[0]->drawn - start);
        }
        isOver = true; pace.join();
        tell(QStringLiteral("signals, %1: the main thread is held for %2 ms at a slide change, %3 at worst; %4 with the video alone; at least %5 frames drawn of the 30 of a transition and 3 of the video after it")
            .arg(QLatin1String(QTest::currentDataTag())).arg(middle(changes), 0, 'f', 1).arg(*std::max_element(changes.begin(), changes.end()), 0, 'f', 1).arg(quiet, 0, 'f', 1).arg(least));
        for (const auto &o : outs) delete o->surface;
        outs.clear(); p.context.mediaSurfaces = nullptr;
        if (isServer()) return; // it has no graphics chip, and other tests run beside this one
#ifdef QT_NO_DEBUG
        if (outputs == 1) QVERIFY(middle(changes) < 8); // on a computer that does other things at the same time single ones may be longer
#endif
        QVERIFY(least >= 31);
    }
    /// The same in windows, which wait for their display. They can be tried only where nobody looks at it, so this measures on the Windows servers and sets no limit.
    /// Small windows cost a processor that has to draw them itself next to nothing: what is left is the waiting for the display, as on a computer with a graphics chip.
    void inRealWindows_data()
    {
        QTest::addColumn<int>("outputs"); QTest::addColumn<double>("part");
        QTest::newRow("one window") << 1 << 1.0; QTest::newRow("three windows") << 3 << 1.0; QTest::newRow("one small window") << 1 << 0.2; QTest::newRow("three small windows") << 3 << 0.2;
    }
    void inRealWindows()
    {
#ifndef Q_OS_WIN
        QSKIP("only on the Windows servers, where nobody looks at the display");
#endif
        if (!isServer()) QSKIP("only on the servers, where nobody looks at the display");
        if (!qEnvironmentVariableIsSet("AMVON_SPEED")) QSKIP("measured by itself, after the other tests");
        if (qgetenv("QSG_RENDER_LOOP") != "threaded") { // as in the program; it is read once, before the first window
            QProcess c; auto e = QProcessEnvironment::systemEnvironment(); e.insert(QStringLiteral("QSG_RENDER_LOOP"), QStringLiteral("threaded")); c.setProcessEnvironment(e); c.setProcessChannelMode(QProcess::MergedChannels);
            c.start(QCoreApplication::applicationFilePath(), {QStringLiteral("SpeedTests"), QStringLiteral("inRealWindows:") + QLatin1String(QTest::currentDataTag())});
            QVERIFY(c.waitForFinished(60000)); QVERIFY2(c.exitCode() == 0, c.readAll().constData());
            return;
        }
        QFETCH(int, outputs); QFETCH(double, part);
        const auto look = [](Hold &h) { return QStringLiteral("%1 ms (%2 over 8, %3 over 16)").arg(h.most(), 0, 'f', 1).arg(int(h.over8)).arg(int(h.over16)); };
        QString nothing, still, playing; { Hold h; go(1000); nothing = look(h); }
        Film film; Place p; p.context.mediaSurfaces = &film; auto &live = p.live;
        live.setSlideTransition({Transition::Kind::Dissolve, 0.5});
        SystemDisplays all; const auto l = all.displays(); QVERIFY(!l.isEmpty());
        std::vector<std::unique_ptr<OutputWindow>> windows; std::atomic<int> drawn{0};
        for (int k = 0; k < outputs; ++k) {
            OutputPlan::Item i; i.key = {p.screen(), k}; i.size = {1920, 1080}; i.place.kind = OutputPlan::Place::Kind::Display; i.place.display = l[0]; i.place.frame = l[0].frame;
            if (part < 1) { i.target.frame = {k * 0.3, 0.1, part, part}; i.place.frame = area(i.target, l[0].frame); }
            windows.push_back(std::make_unique<OutputWindow>(i)); windows.back()->open(i, false, {});
        }
        connect(windows.back().get(), &QQuickWindow::frameSwapped, this, [&drawn] { ++drawn; }, Qt::DirectConnection);
        go(500); { Hold h; go(1000); still = look(h); }
        live.setMedia(LiveMedia{MediaItem(), QUuid::createUuid()});
        const auto change = [&](int n) { LiveSlide s; s.cueID = QString::number(n); s.slide = verse(n); live.setSlide(s); };
        change(0); go(1000);
        { Hold h; go(1000); playing = look(h); }
        std::vector<double> changes, quick; int least = 1000;
        for (int n = 1; n <= 10; ++n) { const int before = drawn; Hold h; change(n); go(600); changes.push_back(h.most()); least = std::min(least, drawn - before); }
        for (int n = 11; n <= 20; ++n) { Hold h; change(n); go(150); quick.push_back(h.most()); } // each cuts the transition before it short
        tell(QStringLiteral("%1, %2 Hz: the main thread is held for %3 ms at a slide change, %4 at worst; %5 while skipping through slides; at least %6 frames in 0.6 s. In a second: before any window %7, with still windows %8, with a video %9")
            .arg(QLatin1String(QTest::currentDataTag())).arg(l[0].refresh).arg(middle(changes), 0, 'f', 1).arg(*std::max_element(changes.begin(), changes.end()), 0, 'f', 1).arg(middle(quick), 0, 'f', 1).arg(least).arg(nothing, still, playing));
        QVERIFY(least > 0);
        windows.clear(); p.context.mediaSurfaces = nullptr;
    }
};
AMVON_TEST(SpeedTests)
#include "SpeedTests.moc"
