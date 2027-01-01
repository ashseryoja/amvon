#include "Desk.h"
#include "ShowUI/Bench.h"
#include <QElapsedTimer>
#include <QSGImageNode>

using namespace amvon;
using namespace amvon::tests;

namespace {
/// A film that hands a new picture to the graphics chip for every frame, the slowest way there is.
class Film : public QQuickItem {
public:
    explicit Film(QQuickItem *parent) : QQuickItem(parent)
    {
        setFlag(ItemHasContents);
        for (int i = 0; i < 2; ++i) { QImage p(1920, 1080, QImage::Format_RGBA8888_Premultiplied); p.fill(QColor(30 + i * 40, 60, 90)); pictures.append(p); }
    }
    static inline int shown = 0;
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override
    {
        auto *n = static_cast<QSGImageNode *>(old);
        if (!n) { n = window()->createImageNode(); n->setOwnsTexture(true); }
        n->setTexture(window()->createTextureFromImage(pictures[++shown % 2]));
        n->setRect(boundingRect());
        QMetaObject::invokeMethod(this, [this] { update(); }, Qt::QueuedConnection);
        return n;
    }
private:
    QList<QImage> pictures;
};
struct Films : MediaSurfaceProvider {
    QQuickItem *makeItem(const LiveMedia &, QQuickItem *parent) override { return new Film(parent); }
    QQuickItem *makeInputItem(const QUuid &, QQuickItem *) override { return nullptr; }
};
}

/// 500 slides, scrolled and shown. Runs only with AMVON_BENCH=1, in the optimised build: `AMVON_RELEASE=1 AMVON_BENCH=1 AMVON_ONLY=ShowUI scripts/w test Speed`.
class Speed : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { if (!qEnvironmentVariableIsSet("AMVON_BENCH")) QSKIP("AMVON_BENCH is not set"); }
    void fiveHundredSlides()
    {
        qunsetenv("AMVON_BENCH"); // the pages would begin a measurement of their own
        QList<Part> parts;
        for (int g = 0; g < 100; ++g) { QStringList l; for (int i = 0; i < 5; ++i) l.append(QStringLiteral("Line %1 of the part %2\nand a second line below it").arg(i).arg(g)); parts.append({QStringLiteral("%1 %2").arg(g % 2 ? "Chorus" : "Verse").arg(g), l}); }
        Easel easel;
        Films films;
        Desk d(Desk::whole(), {1920, 1080}, [&](AppContext &c) { c.mediaSurfaces = &films; }, &easel);
        d.p.open(song("Long", parts));
        for (int i = 0; i < 100; ++i) d.settle(5);
        QCOMPARE(d.m->slides->count(), 500);
        auto *board = Bench::board(d.window.contentItem());
        QVERIFY(board);
        /// `work` gets the seconds since the start of the part. Every frame has 1/60 s, as on a common screen.
        const auto measure = [&](const QString &name, double seconds, const std::function<void(double)> &work) {
            Bench::Times main, render;
            QElapsedTimer t, whole;
            whole.start();
            for (int i = 0; i < int(seconds * 60); ++i) {
                t.start();
                work(i / 60.0);
                QCoreApplication::processEvents();
                easel.prepare();
                main.add(t.nsecsElapsed() / 1e6);
                t.start();
                easel.draw();
                render.add(t.nsecsElapsed() / 1e6);
                const qint64 left = qint64((i + 1) * 1000 / 60) - whole.elapsed();
                if (left > 0) QThread::msleep(ulong(left));
            }
            qInfo("%s", qPrintable(main.text(name + ", main")));
            qInfo("%s", qPrintable(render.text(name + ", drawing")));
            return main;
        };
        const auto scroll = [&](double t) { board->setProperty("contentY", Bench::place(t, Bench::room(board))); };
        double last = 0;
        const auto step = [&](double t) { if (t < last) last = 0; if (t - last > 0.4) { last = t; d.m->step(1); } };
        for (const char *style : {"grid", "list", "text"}) {
            d.m->options->setStyle(QLatin1String(style));
            for (int i = 0; i < 20; ++i) d.settle(5);
            measure(QStringLiteral("%1, first time").arg(QLatin1String(style)), 4, scroll);
            measure(QStringLiteral("%1, again").arg(QLatin1String(style)), 4, scroll);
        }
        d.m->options->setStyle(QStringLiteral("grid"));
        measure(QStringLiteral("showing slides"), 4, step);
        MediaItem film;
        film.name = QStringLiteral("film");
        film.kind = MediaItem::Kind::Video;
        film.path = QStringLiteral("/film.mp4");
        d.p.live.setMedia(LiveMedia(film));
        for (int i = 0; i < 40; ++i) d.settle(5);
        const int before = Film::shown;
        const auto a = measure(QStringLiteral("film, scrolling"), 4, scroll);
        const auto b = measure(QStringLiteral("film, showing slides"), 4, step);
        QVERIFY(Film::shown > before + 100);
        for (const auto &x : {a, b}) QVERIFY(*std::max_element(x.all.begin(), x.all.end()) < 16.7);
    }
};
AMVON_TEST(Speed)
#include "Speed.moc"
