#include "Bench.h"
#include "Render/SlideThumbnail.h"
#include <QElapsedTimer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>

using namespace amvon;
using namespace amvon::tests;

class ThumbnailTests : public QObject {
    Q_OBJECT
    static ProSlide plain(const ProColor &c, const QString &words = {})
    {
        QList<ProElement> e;
        if (!words.isEmpty()) e.append(textBox(QStringLiteral("Main"), tests::words(words, QStringLiteral("Helvetica"), 200), {0, 0, 1920, 1080}));
        return makeSlide(e, c);
    }
    static QVariant value(const ProSlide &s) { return QVariant::fromValue(s); }
    static QColor at(const QImage &i, double x, double y) { return i.pixelColor(int(x), int(y)); }
    /// Frames until there is nothing left to draw.
    static QImage settle(FrameRenderer &f)
    {
        auto i = f.image(steadySeconds());
        const auto before = Thumbnails::shared()->drawn();
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 5000) { QTest::qWait(5); i = f.image(steadySeconds()); if (!Thumbnails::shared()->isBusy() && (Thumbnails::shared()->drawn() > before || t.elapsed() > 40)) break; }
        QTest::qWait(1);
        return f.image(steadySeconds());
    }
private slots:
    void init() { Thumbnails::shared()->clear(); }
    void showsTheSlideWithRoundCorners()
    {
        FrameRenderer f({200, 200});
        if (!f.isReady()) QSKIP("No graphics device");
        SlideThumbnail t(f.root());
        t.setSize({160, 90}); t.setRadius(20);
        t.setSlide(value(plain(red)));
        QVERIFY(!t.isReady());
        const auto i = settle(f);
        QVERIFY(t.isReady());
        QCOMPARE(at(i, 80, 45), QColor(Qt::red));
        QCOMPARE(at(i, 80, 0), QColor(Qt::red));
        QVERIFY(at(i, 1, 1).red() < 10);
        QVERIFY(at(i, 158, 88).red() < 10);
        QCOMPARE(at(i, 8, 8), QColor(Qt::red));
        // The next one has the same slide, so it is there with the first frame.
        const int drawn = Thumbnails::shared()->drawn();
        SlideThumbnail u(f.root());
        u.setPosition({0, 100}); u.setSize({160, 90});
        u.setSlide(value(plain(red)));
        auto other = t.slide().value<ProSlide>();
        u.setSlide(value(other));
        const auto j = f.image(steadySeconds());
        QCOMPARE(at(j, 0, 100), QColor(Qt::red));
        QCOMPARE(Thumbnails::shared()->drawn(), drawn);
        t.setSlide({});
        QVERIFY(at(f.image(steadySeconds()), 80, 45).red() < 10);
    }
    void showsAFileThatTookThePlaceOfAnother()
    {
        FrameRenderer f({160, 90});
        if (!f.isReady()) QSKIP("No graphics device");
        const QTemporaryDir place;
        const QString path = place.path() + QStringLiteral("/a.png");
        const auto paint = [&](Qt::GlobalColor c, int side) { QImage i(side, side, QImage::Format_RGB32); i.fill(c); return i.save(path); };
        QVERIFY(paint(Qt::red, 40));
        auto e = colorBox({0, 0, 1920, 1080}, blue);
        fillWith(e, ProMedia(QUrl::fromLocalFile(path), ProMedia::Content::Image, {40, 40}));
        SlideThumbnail t(f.root());
        t.setSize({160, 90});
        t.setSlide(value(makeSlide({e})));
        QCOMPARE(at(settle(f), 80, 45), QColor(Qt::red));
        QVERIFY(paint(Qt::green, 60));
        QSignalSpy told(Thumbnails::shared(), &Thumbnails::replaced);
        Thumbnails::shared()->lookAgain();
        QTRY_COMPARE(told.size(), 1);
        QCOMPARE(at(settle(f), 80, 45), QColor(Qt::green));
        Thumbnails::shared()->lookAgain();
        QTest::qWait(60);
        QCOMPARE(told.size(), 1);
    }
    void isNeverEmptyWhileTheSlideChanges()
    {
        FrameRenderer f({160, 90});
        if (!f.isReady()) QSKIP("No graphics device");
        SlideThumbnail t(f.root());
        t.setSize({160, 90});
        t.setSlide(value(plain(red)));
        settle(f);
        for (int n = 0; n < 6; ++n) {
            const auto next = n % 2 ? red : blue;
            t.setSlide(value(plain(next, QString::number(n))));
            const int before = Thumbnails::shared()->drawn();
            while (Thumbnails::shared()->drawn() == before) {
                const auto c = at(f.image(steadySeconds()), 3, 3);
                QVERIFY2(c.red() + c.blue() == 255, qPrintable(c.name()));
                QTest::qWait(1);
            }
            QCOMPARE(at(f.image(steadySeconds()), 3, 3), next.color());
        }
    }
    void followsItsSize()
    {
        FrameRenderer f({640, 360});
        if (!f.isReady()) QSKIP("No graphics device");
        SlideThumbnail t(f.root());
        t.setSize({160, 90});
        t.setSlide(value(plain(red, QStringLiteral("Morning"))));
        settle(f);
        const int before = Thumbnails::shared()->drawn();
        // While the slider moves, the picture there is gets larger; nothing is drawn.
        for (int w = 170; w <= 640; w += 47) { t.setSize({double(w), w * 9 / 16.0}); QCOMPARE(at(f.image(steadySeconds()), w - 3, w * 9 / 16 - 3), QColor(Qt::red)); }
        t.setSize({640, 360});
        const auto soft = f.image(steadySeconds());
        QCOMPARE(Thumbnails::shared()->drawn(), before);
        QTest::qWait(150);
        const auto sharp = settle(f);
        QCOMPARE(Thumbnails::shared()->drawn(), before + 1);
        const auto grey = [](const QImage &i) { int n = 0; for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) if (const int g = qGreen(i.pixel(x, y)); g > 30 && g < 225) ++n; return n; };
        QVERIFY2(grey(sharp) * 2 < grey(soft), qPrintable(QStringLiteral("%1 %2").arg(grey(sharp)).arg(grey(soft))));
    }
    void hundredsInAList()
    {
        FrameRenderer f({640, 360});
        if (!f.isReady()) QSKIP("No graphics device");
        QVariantList slides;
        for (int n = 0; n < 500; ++n) slides.append(value(plain(n % 2 ? ProColor(1, 0, 0) : ProColor(0, 0, 1), QStringLiteral("Slide %1").arg(n))));
        QQmlEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("slides"), slides);
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport Amvon.Render\nGridView { width: 640; height: 360; cellWidth: 160; cellHeight: 90; cacheBuffer: 360; reuseItems: true; model: 500; delegate: SlideThumbnail { required property int index; width: 160; height: 90; slide: slides[index] } }", {});
        std::unique_ptr<QQuickItem> grid(qobject_cast<QQuickItem *>(c.create()));
        QVERIFY2(grid, qPrintable(c.errorString()));
        grid->setParentItem(f.root());
        auto *work = Thumbnails::shared();
        // Those in sight first.
        const int start = work->drawn();
        f.image(steadySeconds());
        QVERIFY(work->waiting() > 10);
        while (work->drawn() < start + 24) { QTest::qWait(1); }
        const auto i = f.image(steadySeconds());
        for (int n = 0; n < 16; ++n) QCOMPARE(at(i, n % 4 * 160 + 3, n / 4 * 90 + 3), n % 2 ? QColor(Qt::red) : QColor(Qt::blue));
        // Rushing to the end: what was passed is not drawn.
        const int before = work->drawn();
        QElapsedTimer t;
        double most = 0;
        for (int y = 0; y < 125 * 90 - 360; y += 180) { t.start(); grid->setProperty("contentY", y); f.image(steadySeconds()); most = qMax(most, t.nsecsElapsed() / 1e6); }
        grid->setProperty("contentY", 125 * 90 - 360);
        settle(f);
        qInfo("longest frame %.1f ms, drawn %d of 500, %.1f MB kept", most, work->drawn() - before, double(work->bytes()) / (1 << 20));
        const auto j = f.image(steadySeconds());
        QCOMPARE(at(j, 3, 273), QColor(Qt::blue));
        QCOMPARE(at(j, 637, 273), QColor(Qt::red));
        QVERIFY(work->drawn() - before < 480);
        // Back at the top everything is still there.
        grid->setProperty("contentY", 0);
        const int now = work->drawn();
        const auto k = f.image(steadySeconds());
        QCOMPARE(at(k, 3, 3), QColor(Qt::blue));
        QCOMPARE(work->drawn(), now);
    }
    void keepsToItsMemory()
    {
        auto *work = Thumbnails::shared();
        FrameRenderer f({1920, 1080});
        if (!f.isReady()) QSKIP("No graphics device");
        SlideThumbnail t(f.root());
        t.setSize({1920, 1080});
        for (int n = 0; n < 16; ++n) { t.setSlide(value(plain(n % 2 ? red : blue, QString::number(n)))); settle(f); QVERIFY(work->bytes() <= Thumbnails::limit); }
        QVERIFY(work->bytes() > Thumbnails::limit / 2);
    }
    void wearsTheStyleOfAScreen()
    {
        Place p;
        FrameRenderer f({160, 90});
        if (!f.isReady()) QSKIP("No graphics device");
        ProTheme theme;
        ProTheme::Slide style;
        style.setName(QStringLiteral("Green"));
        style.setSlide(makeSlide({textBox(QStringLiteral("Main"), words(QStringLiteral("Main text"), QStringLiteral("Helvetica"), 300, green), {0, 0, 1920, 1080})}));
        theme.slides = {style};
        QDir().mkpath(p.ws.themesPath() + QStringLiteral("/Made up"));
        files::write(p.ws.themesPath() + QStringLiteral("/Made up/Theme"), theme.encoded());
        auto look = p.context.look();
        auto s = look.screen(p.screen());
        s.theme = ThemeReference{QStringLiteral("Made up"), style.id()};
        look.screens.insert(p.screen(), s);
        p.live.setEditedLook(look);
        SlideThumbnail t(f.root());
        t.setSize({160, 90});
        t.setSlide(value(makeSlide({textBox(QStringLiteral("Main"), words(QStringLiteral("Words"), QStringLiteral("Helvetica"), 300), {0, 0, 1920, 1080})})));
        // White letters as in the file, green ones in the style.
        const auto isGreen = [&] { const auto i = settle(f); int green = 0, white = 0; for (int y = 0; y < 90; ++y) for (int x = 0; x < 160; ++x) { const auto c = i.pixelColor(x, y); green += c.green() > 200 && c.red() < 50; white += c.red() > 200; } return green > 50 && !white ? 1 : white > 50 && !green ? 0 : -1; };
        QCOMPARE(isGreen(), 0);
        t.setScreenID(p.screen().toString(QUuid::WithoutBraces));
        QCOMPARE(isGreen(), 1);
        s.theme.reset();
        look.screens.insert(p.screen(), s);
        p.live.setEditedLook(look);
        QCoreApplication::processEvents();
        QCOMPARE(isGreen(), 0);
    }
    void timersCount()
    {
        Place p;
        FrameRenderer f({320, 180});
        if (!f.isReady()) QSKIP("No graphics device");
        TimerSpec timer; timer.name = QStringLiteral("T");
        p.ws.timers.set({timer});
        auto e = textBox(QStringLiteral("Main"), words(QStringLiteral("0:00"), QStringLiteral("Helvetica"), 400), {0, 0, 1920, 1080});
        setTextLink(e, link(3, [](WireMessage &m) { m.setString(2, QStringLiteral("T")); }));
        SlideThumbnail t(f.root());
        t.setSize({320, 180});
        t.setSlide(value(makeSlide({e}, red)));
        t.setLive(true);
        p.live.setTimerText({{timer.id, QStringLiteral("8:88")}});
        const auto wide = settle(f);
        p.live.setTimerText({{timer.id, QStringLiteral("1:11")}});
        QCoreApplication::processEvents();
        const auto thin = settle(f);
        const auto ink = [](const QImage &i) { int n = 0; for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) n += qGreen(i.pixel(x, y)) > 128; return n; };
        QVERIFY2(ink(wide) > ink(thin) * 1.5, qPrintable(QStringLiteral("%1 %2").arg(ink(wide)).arg(ink(thin))));
        // Nothing is drawn while the text stays the same.
        const int before = Thumbnails::shared()->drawn();
        p.live.setTimerSeconds({{timer.id, 11}});
        QCoreApplication::processEvents();
        settle(f);
        QCOMPARE(Thumbnails::shared()->drawn(), before);
    }
};
AMVON_TEST(ThumbnailTests)
#include "ThumbnailTests.moc"
