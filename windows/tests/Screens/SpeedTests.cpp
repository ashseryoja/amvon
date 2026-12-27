#include "../Render/Bench.h"
#include "Screens/NDI/SignalOutput.h"
#include <QEventLoop>
#include <QElapsedTimer>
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
        QObject ear;
        std::thread asker;
        Hold() : asker([this] {
            while (!isOver) {
                std::atomic<bool> isHeard{false};
                const double asked = steadySeconds();
                QMetaObject::invokeMethod(&ear, [&isHeard] { isHeard = true; }, Qt::QueuedConnection);
                while (!isHeard && !isOver) std::this_thread::sleep_for(std::chrono::microseconds(100));
                longest = std::max(longest.load(), (steadySeconds() - asked) * 1000);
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
private slots:
    void aSlideChangesUnderAVideo_data() { QTest::addColumn<int>("outputs"); QTest::newRow("one output") << 1; QTest::newRow("three outputs") << 3; }
    void aSlideChangesUnderAVideo()
    {
        QFETCH(int, outputs);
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
        std::sort(changes.begin(), changes.end());
        qInfo("SPEED the main thread is held for %.1f ms at a slide change, %.1f at worst; %.1f with the video alone; at least %d frames drawn of the 30 of a transition and 3 of the video after it", changes[changes.size() / 2], changes.back(), quiet, least);
        for (const auto &o : outs) delete o->surface;
        outs.clear(); p.context.mediaSurfaces = nullptr;
#ifdef QT_NO_DEBUG
        if (outputs == 1) QVERIFY(changes[changes.size() / 2] < 8); // on a computer that does other things at the same time single ones may be longer
#endif
        QVERIFY(least >= 31);
    }
};
AMVON_TEST(SpeedTests)
#include "SpeedTests.moc"
