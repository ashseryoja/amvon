#include "Bench.h"
#include "Render/Motion.h"
#include "Render/OutputNodes.h"

using namespace amvon;
using namespace amvon::tests;
using K = Transition::Kind;
Q_DECLARE_METATYPE(amvon::Transition::Kind)

class TransitionTests : public QObject {
    Q_OBJECT
    static void start(Bench &b, K kind, const ProColor &from = red, const ProColor &to = green) { b.put(makeSlide({}, from)); b.put(makeSlide({}, to), {kind, 10}); }
private slots:
    void drawsWithoutAWindow() { FrameRenderer f({64, 64}); QVERIFY(f.isReady()); QCOMPARE(f.window()->effectiveDevicePixelRatio(), 1.0); QVERIFY(!f.window()->isVisible()); }
    void cutIsImmediate() { Bench b; start(b, K::Cut); const auto p = b.pixels().at(960, 540); QVERIFY(p.g > 0.95); QVERIFY(p.r < 0.05); }
    void dissolveBetweenSolidSlidesNeverDips()
    {
        Bench b; start(b, K::Dissolve);
        QVERIFY(b.pixels().at(960, 540).r > 0.95);
        for (const double t : {1.0, 3.0, 5.0, 7.0}) { const auto p = b.pixels(t).at(960, 540); QVERIFY2(near(p.r + p.g, 1, 0.02), qPrintable(QString::number(p.r + p.g))); }
        const auto half = b.pixels(5).at(960, 540); QVERIFY(near(half.r, 0.5)); QVERIFY(near(half.g, 0.5));
        QVERIFY(b.pixels(9.99).at(960, 540).g > 0.95);
    }
    void dissolveFromSolidToTransparentShowsWhatIsBelow()
    {
        Bench b; b.put(makeSlide({}, red)); b.put(makeSlide({colorBox({0, 0, 960, 1080}, green)}), {K::Dissolve, 10});
        const auto p = b.pixels(5);
        QVERIFY(near(p.at(400, 540).r, 0.5)); QVERIFY(near(p.at(400, 540).g, 0.5)); QVERIFY(near(p.at(1500, 540).r, 0.5)); QVERIFY(p.at(1500, 540).g < 0.05);
    }
    void aSlideOfSeveralPartsFadesAsOne()
    {
        // The box that appears by a build is a part of its own; the background must not shine through it.
        auto box = colorBox({0, 0, 960, 1080}, green); setBuildIn(box, build(ProBuild::Start::WithSlide));
        Bench b; b.put(makeSlide({box}, blue), {K::Dissolve, 10});
        const auto p = b.pixels(5);
        QVERIFY2(near(p.at(400, 540).g, 0.5) && p.at(400, 540).b < 0.05, qPrintable(QStringLiteral("%1 %2").arg(p.at(400, 540).g).arg(p.at(400, 540).b)));
        QVERIFY(near(p.at(1500, 540).b, 0.5));
        QTRY_VERIFY(true);
        const auto end = b.pixels(11); QVERIFY(end.at(400, 540).g > 0.98); QVERIFY(end.at(1500, 540).b > 0.98);
    }
    void fadeThroughBlackIsBlackHalfway() { Bench b; start(b, K::FadeThroughBlack); const auto p = b.pixels(5).at(960, 540); QVERIFY(qMax(p.r, p.g) < 0.06); QVERIFY(b.pixels(1).at(960, 540).r > 0.6); QVERIFY(b.pixels(9).at(960, 540).g > 0.6); }
    void wipeMovesAnEdgeAcross()
    {
        Bench b; start(b, K::Wipe);
        const auto p = b.pixels(5);
        QVERIFY(p.at(200, 540).g > 0.95); QVERIFY(p.at(1700, 540).r > 0.95); QVERIFY(p.at(1700, 540).g < 0.05); QVERIFY(p.at(200, 540).r < 0.05);
        // Without a gap between the two pictures anywhere along the way.
        for (double x = 10; x < 1920; x += 90) { const auto c = p.at(x, 540); QVERIFY(c.r + c.g > 0.97); }
        QVERIFY(b.pixels(9.99).at(1900, 540).g > 0.9);
    }
    void wipeBetweenSlidesOfWords()
    {
        // Neither covers the other: both have a soft edge at the same place.
        Bench b; b.put(makeSlide({colorBox({0, 0, 1920, 500}, red)})); b.put(makeSlide({colorBox({0, 0, 1920, 500}, green)}), {K::Wipe, 10});
        const auto p = b.pixels(5);
        QVERIFY(p.at(200, 200).g > 0.95 && p.at(200, 200).r < 0.05); QVERIFY(p.at(1700, 200).r > 0.95 && p.at(1700, 200).g < 0.05);
    }
    void pushesMoveBothPictures_data()
    {
        QTest::addColumn<K>("kind"); QTest::addColumn<QPointF>("fresh"); QTest::addColumn<QPointF>("old");
        QTest::newRow("left") << K::SlideLeft << QPointF(1800, 540) << QPointF(100, 540); QTest::newRow("right") << K::SlideRight << QPointF(100, 540) << QPointF(1800, 540);
        QTest::newRow("up") << K::SlideUp << QPointF(960, 1000) << QPointF(960, 60); QTest::newRow("down") << K::SlideDown << QPointF(960, 60) << QPointF(960, 1000);
    }
    void pushesMoveBothPictures()
    {
        QFETCH(K, kind); QFETCH(QPointF, fresh); QFETCH(QPointF, old);
        Bench b; start(b, kind);
        const auto p = b.pixels(5);
        QVERIFY(p.at(fresh.x(), fresh.y()).g > 0.95); QVERIFY(p.at(old.x(), old.y()).r > 0.95);
    }
    void zoomGrowsFromTheCentre()
    {
        Bench b; start(b, K::Zoom, ProColor::black(), green);
        const auto p = b.pixels(3);
        QVERIFY(p.at(960, 540).g > 0.1);
        for (const auto &[x, y] : {std::pair(20, 540), std::pair(1900, 540), std::pair(960, 10), std::pair(960, 1070)}) QVERIFY(p.at(x, y).g < 0.02);
    }
    void aTransitionCutShortDoesNotJump_data() { QTest::addColumn<K>("kind"); for (const auto &[n, k] : {std::pair("dissolve", K::Dissolve), std::pair("black", K::FadeThroughBlack), std::pair("left", K::SlideLeft), std::pair("right", K::SlideRight), std::pair("up", K::SlideUp), std::pair("down", K::SlideDown), std::pair("zoom", K::Zoom), std::pair("wipe", K::Wipe)}) QTest::newRow(n) << k; }
    void aTransitionCutShortDoesNotJump()
    {
        QFETCH(K, kind);
        Bench b; b.put(makeSlide({}, red)); b.put(makeSlide({}, green), {kind, 0.6});
        b.wait(0.25);
        const auto before = b.pixels();
        b.put(makeSlide({}, blue), {kind, 0.6});
        const auto after = b.pixels();
        for (const double x : {100.0, 500.0, 960.0, 1400.0, 1800.0}) for (const double y : {60.0, 300.0, 540.0, 1000.0}) {
            const auto p = before.at(x, y), q = after.at(x, y);
            QVERIFY2(near(p.r, q.r, 0.02) && near(p.g, q.g, 0.02) && near(p.b, q.b, 0.02), qPrintable(QStringLiteral("%1 %2: %3 %4 %5, then %6 %7 %8").arg(x).arg(y).arg(p.r).arg(p.g).arg(p.b).arg(q.r).arg(q.g).arg(q.b)));
        }
        QVERIFY(b.pixels(1).at(960, 540).b > 0.95);
    }
    void oldPicturesAreRemoved()
    {
        Bench b;
        const auto count = [&] { int n = 0; for (auto *layers : b.picture->childItems()) for (auto *stack : layers->childItems()) n += int(stack->childItems().size()); return n; };
        for (int i = 0; i < 20; ++i) b.put(makeSlide({}, i % 2 ? green : red), {K::Dissolve, 0.2});
        QVERIFY2(count() <= 7, qPrintable(QString::number(count())));
        b.pixels(1);
        QTRY_COMPARE_WITH_TIMEOUT(count(), 1, 3000);
        b.live.clear(OutputLayer::Slide); b.refresh(); QCOMPARE(count(), 1);
        b.pixels(2);
        QTRY_COMPARE_WITH_TIMEOUT(count(), 0, 3000);
    }
    void theSlideDecidesHowItAppears()
    {
        Bench b; b.put(makeSlide({}, red));
        auto s = makeSlide({}, green); setTransition(s, Transition{K::SlideLeft, 10});
        b.put(s);
        const auto p = b.pixels(5); QVERIFY(p.at(100, 540).r > 0.95); QVERIFY(p.at(1800, 540).g > 0.95);
        auto c = makeSlide({}, blue); setTransition(c, Transition{K::Cut, 0});
        b.put(c, {K::Dissolve, 10}); QVERIFY(b.pixels().at(960, 540).b > 0.95);
    }
};
AMVON_TEST(TransitionTests)

namespace {
/// Coloured rectangles instead of the media module.
struct FakeMedia : MediaSurfaceProvider {
    bool inFront = false, isLate = false;
    QHash<QString, QColor> colors;
    int made = 0;
    QQuickItem *make(const QColor &c, QQuickItem *parent) { ++made; auto *i = new ColorItem(parent); i->setColor(c); i->setSize(parent->size()); return i; }
    QQuickItem *makeItem(const LiveMedia &m, QQuickItem *parent) override { return isLate ? nullptr : make(colors.value(m.item.name, Qt::magenta), parent); }
    QQuickItem *makeInputItem(const QUuid &, QQuickItem *parent) override { return make(QColor(0, 255, 255), parent); }
    bool isInFront(const QUuid &) const override { return inFront; }
};
LiveMedia clip(const QString &name, MediaItem::Kind k = MediaItem::Kind::Video) { LiveMedia m; m.item = MediaItem(name, QString(), k); return m; }
}

/// What lies over what, Looks, and the words of a screen's style.
class LayerTests : public QObject {
    Q_OBJECT
    /// A stripe of its own for every layer, and all of them at the right edge.
    static ProSlide stripe(int n, const ProColor &c) { return makeSlide({colorBox({n * 200.0, 0, 200, 1080}, c), colorBox({1700, 0, 220, 1080}, c)}); }
private slots:
    void layersLieInTheirOrder()
    {
        Place p;
        FakeMedia media; media.colors = {{QStringLiteral("m"), QColor(80, 0, 0)}, {QStringLiteral("a"), QColor(0, 80, 0)}};
        p.context.mediaSurfaces = &media;
        PropSpec prop; prop.slide = stripe(3, ProColor(1, 0, 1)).raw.encoded(); prop.transition = {K::Cut, 0}; p.ws.props.set({prop});
        MaskSpec mask; mask.slide = stripe(5, ProColor(0.5, 0.5, 0.5)).raw.encoded(); p.ws.masks.set({mask});
        auto look = p.ws.looks.items().first(); look.transition = {K::Cut, 0};
        p.ws.looks.set({look}); p.live.setLook(look.id); p.live.setMediaTransition({K::Cut, 0});
        Bench b(&p);
        const auto edge = [&] { return b.pixels().at(1800, 540); };
        p.live.setVideoInput(QUuid::createUuid()); b.refresh(); QVERIFY(edge().g > 0.9 && edge().b > 0.9);
        p.live.setMedia(clip(QStringLiteral("m"))); b.refresh(); QVERIFY(near(edge().r, 80 / 255.0, 0.02) && edge().g < 0.02);
        media.inFront = true; p.live.setRecording(true); b.refresh(); QVERIFY2(edge().g > 0.9 && edge().b > 0.9, "an input in front lies over the media");
        media.inFront = false; p.live.setRecording(false); b.refresh(); QVERIFY(near(edge().r, 80 / 255.0, 0.02));
        b.put(stripe(1, red)); QVERIFY(edge().r > 0.9);
        p.live.setAnnouncementMedia(clip(QStringLiteral("a"))); b.refresh(); QVERIFY2(near(edge().g, 80 / 255.0, 0.02) && edge().r < 0.02, "over the main slide");
        LiveSlide a; a.slide = stripe(2, blue); p.live.setAnnouncement(a); b.refresh(); QVERIFY(edge().b > 0.9 && edge().r < 0.1);
        p.live.setProps({prop.id}); b.refresh(); QVERIFY(edge().r > 0.9 && edge().b > 0.9);
        p.live.setShownTimer(LiveTimer{QUuid::createUuid(), stripe(4, ProColor(1, 1, 0)), {K::Cut, 0}}); b.refresh(); QVERIFY(edge().r > 0.9 && edge().g > 0.9 && edge().b < 0.1);
        LookSpec::Screen s; s.mask = mask.id; look.screens[p.screen()] = s; p.ws.looks.set({look}); b.refresh();
        QVERIFY2(near(edge().r, 0.5, 0.02) && near(edge().g, 0.5, 0.02), qPrintable(edge().color().name(QColor::HexArgb)));
        const auto now = b.pixels();
        QVERIFY(now.at(500, 540).b > 0.9); QVERIFY(now.at(700, 540).r > 0.9 && now.at(700, 540).b > 0.9); QVERIFY(now.at(900, 540).g > 0.9);
        QVERIFY2(near(now.at(300, 540).g, 80 / 255.0, 0.02), "the picture of the announcements covers the main slide");
        p.context.mediaSurfaces = nullptr;
    }
    void aLookDecidesWhatAScreenShows()
    {
        Place p;
        FakeMedia media; media.colors = {{QStringLiteral("m"), QColor(0, 0, 255)}};
        p.context.mediaSurfaces = &media;
        auto full = p.ws.looks.items().first(); full.transition = {K::Dissolve, 10};
        auto words = full; words.id = QUuid::createUuid(); LookSpec::Screen s; s.layers = {OutputLayer::Slide}; words.screens[p.screen()] = s;
        p.ws.looks.set({full, words}); p.live.setLook(full.id); p.live.setMediaTransition({K::Cut, 0});
        Bench b(&p);
        p.live.setMedia(clip(QStringLiteral("m"))); b.put(makeSlide({colorBox({0, 0, 960, 1080}, red)}));
        QVERIFY(b.pixels().at(1500, 540).b > 0.95);
        p.live.setLook(words.id); b.refresh();
        QVERIFY2(near(b.pixels(5).at(1500, 540).b, 0.5), "leaves with the transition of the Look"); QVERIFY(b.pixels(5).at(500, 540).r > 0.95); QVERIFY(b.pixels(11).at(1500, 540).b < 0.02);
        b.wait(11);
        // Another Look shown for judging it, without a change on air.
        b.picture->setLook(full); b.picture->refresh(); QVERIFY(b.pixels().at(1500, 540).b > 0.95);
        b.picture->setLook(std::nullopt); b.picture->refresh(); QVERIFY(b.pixels().at(1500, 540).b < 0.05);
        p.context.mediaSurfaces = nullptr;
    }
    void theStyleOfAScreenMovesTheWords()
    {
        Place p;
        const auto style = theme(p.ws);
        auto *doc = p.context.documents()->document(song(p.ws));
        QVERIFY(p.context.commands()->show(doc->sequence()[0].cue.id(), doc));
        Bench b(&p, false, {960, 540});
        QVERIFY(b.pixels().ink({200, 600, 1500, 300}) > 0.005); // the second language
        auto look = p.ws.looks.items().first(); LookSpec::Screen s; s.theme = style; look.screens[p.screen()] = s; look.transition = {K::Cut, 0};
        p.ws.looks.set({look}); b.refresh();
        const auto now = b.pixels();
        QCOMPARE(now.ink({0, 520, 1920, 560}), 0.0); QVERIFY(now.ink({92, 60, 1735, 448}) > 0.02);
        // Announcements look the way they were made.
        auto a = *p.live.slide(); a.stamp = QUuid::createUuid(); p.live.setSlide(std::nullopt); p.live.setAnnouncement(a); b.refresh();
        QVERIFY(b.pixels().ink({200, 600, 1500, 300}) > 0.005);
    }
    void editsAppearWithoutATransition()
    {
        Bench b; b.put(makeSlide({}, red), {K::Dissolve, 10}); b.wait(11);
        auto s = *b.live.slide(); s.slide = makeSlide({}, green); b.live.setSlide(s); b.refresh();
        QVERIFY(b.pixels().at(960, 540).g > 0.95);
    }
    void mediaFadesByItsOwnSettings()
    {
        Place p;
        FakeMedia media; media.colors = {{QStringLiteral("a"), QColor(255, 0, 0)}, {QStringLiteral("b"), QColor(0, 255, 0)}};
        p.context.mediaSurfaces = &media;
        p.live.setMediaTransition({K::Cut, 0});
        Bench b(&p);
        p.live.setMedia(clip(QStringLiteral("a"))); b.refresh(); QVERIFY(b.pixels().at(960, 540).r > 0.95);
        auto next = clip(QStringLiteral("b")); next.item.editSettings([](MediaOptions &o) { o.fadeIn = 10; }); p.live.setMedia(next); b.refresh();
        const auto half = b.pixels(5).at(960, 540); QVERIFY(near(half.r, 0.5) && near(half.g, 0.5));
        QCOMPARE(media.made, 2);
        p.live.setAudioRemaining(3); p.live.setRecording(true); b.refresh(); QCOMPARE(media.made, 2);
        p.context.mediaSurfaces = nullptr;
    }
    void aPictureThatComesLaterIsAskedForAgain()
    {
        Place p;
        FakeMedia media; media.isLate = true;
        p.context.mediaSurfaces = &media;
        Bench b(&p);
        p.live.setMedia(clip(QStringLiteral("x"))); b.refresh(); QCOMPARE(media.made, 0);
        media.isLate = false; b.refresh(); QCOMPARE(media.made, 1);
        p.context.mediaSurfaces = nullptr;
    }
    void theBackgroundOfTheScreenAndTheKeySignal()
    {
        Place p;
        auto screens = p.ws.screens.items(); for (auto &s : screens) s.background = ProColor(0, 0, 1); p.ws.screens.set(screens);
        Bench b(&p);
        b.put(makeSlide({colorBox({0, 0, 960, 1080}, ProColor(1, 1, 1, 0.5))}));
        QVERIFY(b.pixels().at(1500, 540).b > 0.95); QVERIFY(b.pixels().at(500, 540).a > 0.99);
        b.picture->setKey(true);
        QVERIFY(b.pixels().at(1500, 540).a < 0.01); QVERIFY(near(b.pixels().at(500, 540).a, 0.5, 0.02));
    }
    void aScreenOfOtherProportionsKeepsThem()
    {
        Bench b(nullptr, false, {200, 200});
        b.put(makeSlide({colorBox({0, 0, 1920, 1080}, red)}));
        const auto i = b.pixels().image;
        QVERIFY(i.pixelColor(100, 100).red() > 250); QCOMPARE(i.pixelColor(100, 20).alpha(), 0); QCOMPARE(i.pixelColor(100, 180).alpha(), 0);
        QVERIFY(i.pixelColor(0, 100).red() > 250 && i.pixelColor(199, 100).red() > 250);
    }
    void everyPixelIsCovered_data() { QTest::addColumn<QSize>("size"); for (const auto &s : {QSize(1366, 768), QSize(1280, 800), QSize(1024, 768), QSize(1080, 1920), QSize(853, 480)}) QTest::addRow("%dx%d", s.width(), s.height()) << s; }
    void everyPixelIsCovered()
    {
        QFETCH(QSize, size);
        Place p;
        auto screens = p.ws.screens.items(); for (auto &s : screens) s.size = ProSize{double(size.width()), double(size.height())}; p.ws.screens.set(screens);
        Bench b(&p, false, size);
        // A slide of 16 to 9 with a background, a part of its own on it.
        auto box = colorBox({0, 0, 1920, 1080}, green); setBuildIn(box, build(ProBuild::Start::WithSlide));
        for (const auto &s : {makeSlide({}, red), makeSlide({textBox({}, words(QStringLiteral("x")))}, red), makeSlide({box}, red)}) {
            b.put(s);
            const auto i = b.pixels().image;
            for (const auto &q : {QPoint(0, 0), QPoint(size.width() - 1, 0), QPoint(0, size.height() - 1), QPoint(size.width() - 1, size.height() - 1), QPoint(size.width() / 2, 0), QPoint(0, size.height() / 2)}) { const auto c = i.pixelColor(q); QVERIFY2(c.alpha() == 255 && c.blue() < 3 && c.red() + c.green() > 250, qPrintable(QStringLiteral("%1 %2: %3").arg(q.x()).arg(q.y()).arg(c.name(QColor::HexArgb)))); }
        }
    }
    void aNewSizeIsStretchedAtOnceAndDrawnSharpLater()
    {
        Bench b(nullptr, false, {384, 216});
        b.picture->setSize({192, 108}); b.picture->refresh();
        b.put(makeSlide({textBox({}, words(QStringLiteral("Sharp"), QStringLiteral("HelveticaNeue-Bold"), 300), {0, 200, 1920, 600})}));
        const auto before = b.pixels().image.copy(0, 0, 192, 108);
        b.picture->setSize({384, 216});
        const auto stretched = b.pixels().image;
        QVERIFY(stretched != before && Pixels{stretched}.ink({0, 200, 1920, 600}) > 0.02);
        QTRY_VERIFY_WITH_TIMEOUT(b.pixels().image != stretched, 2000);
        const auto sharp = b.pixels().image;
        Bench fresh(nullptr, false, {384, 216}); fresh.put(makeSlide({textBox({}, words(QStringLiteral("Sharp"), QStringLiteral("HelveticaNeue-Bold"), 300), {0, 200, 1920, 600})}));
        QCOMPARE(sharp, fresh.pixels().image);
    }
};
AMVON_TEST(LayerTests)

/// Things that change or move on a slide that stays.
class LivePictureTests : public QObject {
    Q_OBJECT
private slots:
    void buildsRunOnClicks()
    {
        auto a = colorBox({0, 0, 600, 1080}, red), g = colorBox({660, 0, 600, 1080}, green), c = colorBox({1320, 0, 600, 1080}, blue);
        setBuildIn(a, build(ProBuild::Start::OnClick)); setBuildIn(g, build(ProBuild::Start::AfterPrevious, 1, {K::Dissolve, 1})); setBuildOut(c, build(ProBuild::Start::OnClick));
        Bench b; b.put(makeSlide({a, g, c}));
        const auto at = [&](double t) { const auto p = b.pixels(t); return QList<bool>{p.at(300, 540).r > 0.9, p.at(960, 540).g > 0.9, p.at(1600, 540).b > 0.9}; };
        QCOMPARE(at(0), QList<bool>({false, false, true}));
        QVERIFY(builds::advance(&b.live)); b.refresh();
        QCOMPARE(at(0.05), QList<bool>({true, false, true})); QVERIFY(near(b.pixels(1.5).at(960, 540).g, 0.5, 0.1)); QCOMPARE(at(2.5), QList<bool>({true, true, true}));
        b.wait(2.5);
        QVERIFY(builds::advance(&b.live)); b.refresh(); QCOMPARE(at(0.1), QList<bool>({true, true, false})); QVERIFY(!builds::advance(&b.live));
        auto s = *b.live.slide(); s.buildStep = 0; b.live.setSlide(s); b.refresh(); QCOMPARE(at(0.1), QList<bool>({false, false, true}));
    }
    void buildsMoveThroughTheWholeSlide()
    {
        auto a = colorBox({860, 440, 200, 200}, red); setBuildIn(a, build(ProBuild::Start::WithSlide, 0, {K::SlideLeft, 10}));
        auto w = colorBox({0, 800, 1000, 200}, green); setBuildIn(w, build(ProBuild::Start::WithSlide, 0, {K::Wipe, 10}));
        Bench b; b.put(makeSlide({a, w}));
        const auto p = b.pixels(5);
        QVERIFY(p.at(1900, 540).r > 0.9); QVERIFY(p.at(960, 540).r < 0.1); QVERIFY(p.at(200, 900).g > 0.9); QVERIFY(p.at(800, 900).g < 0.1);
        QVERIFY(b.pixels(11).at(960, 540).r > 0.9);
    }
    void tickerMotion()
    {
        ProScroller s; s.isEnabled = true; s.repeats = true; s.gap = 0.1; s.startsOffScreen = true;
        const TickerMotion m(s, 1000, 400, 100);
        QCOMPARE(m.offset(0), 1000.0); QCOMPARE(m.offset(5), 500.0); QCOMPARE(m.period, 500.0); QCOMPARE(m.copies, 3);
        QVERIFY(near(m.offset(12.5), -250, 1e-6)); QVERIFY2(near(m.offset(15), 0, 1e-6), "starts over without a gap");
        s.repeats = false; const TickerMotion once(s, 1000, 400, 100); QCOMPARE(once.offset(14), -400.0); QCOMPARE(once.offset(99), -400.0);
        QVERIFY(!once.isMoving(20)); QVERIFY(m.isMoving(1e6));
    }
    void scrollingWordsStayInTheirBox_data() { QTest::addColumn<int>("way"); QTest::newRow("left") << 0; QTest::newRow("right") << 1; QTest::newRow("up") << 2; QTest::newRow("down") << 3; }
    void scrollingWordsStayInTheirBox()
    {
        QFETCH(int, way);
        auto e = textBox(QStringLiteral("T"), words(QStringLiteral("moving words ").repeated(12), QStringLiteral("Helvetica-Bold"), 90), {400, 400, 1000, 200});
        ProScroller s; s.isEnabled = true; s.startsOffScreen = true; s.direction = ProScroller::Direction(way); setScroller(e, s);
        Bench b; b.put(makeSlide({e}));
        QVERIFY2(b.pixels().ink({400, 400, 1000, 200}) < 0.01, "starts off the box");
        const auto p = b.pixels(way < 2 ? 3 : 1);
        const ProRect first[]{{1100, 400, 300, 200}, {400, 400, 300, 200}, {400, 500, 1000, 100}, {400, 400, 1000, 100}}, rest[]{{400, 400, 300, 200}, {1100, 400, 300, 200}, {0, 0, 1, 1}, {0, 0, 1, 1}};
        QVERIFY2(p.ink(first[way]) > 0.05, qPrintable(QString::number(p.ink(first[way])))); QVERIFY(p.ink(rest[way]) == 0);
        QCOMPARE(p.ink({0, 0, 390, 1080}), 0.0); QCOMPARE(p.ink({1420, 0, 490, 1080}), 0.0); QCOMPARE(p.ink({0, 0, 1920, 390}), 0.0); QCOMPARE(p.ink({0, 610, 1920, 460}), 0.0);
        QVERIFY(b.picture->isMoving());
    }
    void scrollingWordsHaveSoftEnds()
    {
        auto e = textBox(QStringLiteral("T"), words(QString(200, QChar(0x2588)), QStringLiteral("Helvetica"), 200), {0, 400, 1920, 200});
        ProScroller s; s.isEnabled = true; s.fadeStart = 0.25; s.fadeEnd = 0.25; setScroller(e, s);
        Bench b; b.put(makeSlide({e}));
        const auto p = b.pixels(1);
        QVERIFY(p.at(960, 500).r > 0.9); QVERIFY(near(p.at(240, 500).r, 0.5, 0.1)); QVERIFY(near(p.at(1680, 500).r, 0.5, 0.1)); QVERIFY(p.at(15, 500).r < 0.1);
    }
    void aTimerChangesWithoutATransition()
    {
        Place p;
        TimerSpec t; t.name = QStringLiteral("T"); p.ws.timers.set({t}); p.live.setTimerText({{t.id, QStringLiteral("1:00")}});
        auto e = textBox(QStringLiteral("T"), words(QStringLiteral("0:00"), QStringLiteral("Helvetica-Bold"), 300), {0, 300, 1920, 400});
        setTextLink(e, link(3, [](WireMessage &m) { m.setString(2, QStringLiteral("T")); }));
        Bench b(&p); b.put(makeSlide({e, colorBox({0, 0, 1920, 200}, red)}), {K::Dissolve, 2}); b.pixels(2.5); b.wait(3);
        const auto first = b.pixels();
        p.live.setTimerText({{t.id, QStringLiteral("0:59")}});
        QTRY_VERIFY_WITH_TIMEOUT(b.pixels().image != first.image, 2000);
        const auto now = b.pixels();
        QVERIFY2(now.at(960, 100).r > 0.95, "nothing else flickers"); QVERIFY(now.ink({0, 300, 1920, 400}) > 0.02);
        p.live.setTimerColor({{t.id, green}});
        QTRY_VERIFY_WITH_TIMEOUT([&] { const auto i = b.pixels(); for (double x = 300; x < 1600; x += 10) { const auto c = i.at(x, 500); if (c.g > 0.8 && c.r < 0.2) return true; } return false; }(), 2000);
    }
    void conditionsHideOnAir()
    {
        ProVisibility v; ProVisibility::Condition c; c.kind = ProVisibility::Condition::Kind::Recording; v.conditions = {c};
        auto e = colorBox({0, 0, 1920, 1080}, red); setVisibility(e, v);
        Bench b; b.put(makeSlide({e})); QVERIFY(b.pixels().at(960, 540).r < 0.05);
        b.live.setRecording(true); b.refresh(); QVERIFY(b.pixels(1).at(960, 540).r > 0.9);
        b.live.setRecording(false); b.refresh(); QVERIFY(b.pixels(1).at(960, 540).r < 0.05);
    }
};
AMVON_TEST(LivePictureTests)

class StageTests : public QObject {
    Q_OBJECT
    static StageLayoutSpec::Box box(StageLayoutSpec::Content::Type t, const ProRect &f, double size = 300, const QUuid &id = {}) { StageLayoutSpec::Box b; b.content.type = t; b.content.id = id; b.frame = f; b.size = size; return b; }
private slots:
    void boxesFollowTheShow()
    {
        using T = StageLayoutSpec::Content::Type;
        Place p;
        StageLayoutSpec l; l.boxes = {box(T::CurrentSlideText, {0, 0, 1920, 500}, 200), box(T::NextSlideImage, {0, 540, 960, 540}), box(T::ScreenPreview, {960, 540, 960, 540}, 80, p.screen())};
        p.ws.stageLayouts.set({l});
        Bench b(&p, true, {384, 216});
        QCOMPARE(b.pixels().ink({0, 0, 1920, 500}), 0.0);
        LiveSlide s; s.slide = makeSlide({textBox({}, words(QStringLiteral("Sing")))}, green); s.next = makeSlide({}, blue); p.live.setSlideTransition({K::Cut, 0}); p.live.setSlide(s); b.refresh();
        auto now = b.pixels();
        QVERIFY(now.ink({0, 0, 1920, 500}) > 0.02); QVERIFY(now.at(480, 800).b > 0.95 && now.at(480, 800).g < 0.05);
        QTRY_VERIFY_WITH_TIMEOUT(b.pixels().at(1200, 700).g > 0.95, 2000);
        p.live.setSlide(std::nullopt); b.refresh(); QCOMPARE(b.pixels().ink({0, 0, 1920, 500}), 0.0); QVERIFY(b.pixels().at(480, 800).b < 0.05);
    }
    void timersTakeTheColourAskedFor()
    {
        Place p;
        TimerSpec t; t.name = QStringLiteral("T"); p.ws.timers.set({t}); p.live.setTimerText({{t.id, QStringLiteral("88:88")}});
        StageLayoutSpec l; l.boxes = {box(StageLayoutSpec::Content::Type::Timer, {0, 0, 1920, 500}, 300, t.id)}; p.ws.stageLayouts.set({l});
        Bench b(&p, true);
        const auto lit = [&](bool onlyRed) { const auto i = b.pixels(); int n = 0; for (double y = 5; y < 500; y += 10) for (double x = 5; x < 1920; x += 10) { const auto c = i.at(x, y); if (c.r > 0.6 && (!onlyRed || c.g < 0.2)) ++n; } return n; };
        QVERIFY2(lit(false) > 100, qPrintable(QString::number(lit(false)))); QCOMPARE(lit(true), 0);
        p.live.setTimerColor({{t.id, red}}); b.refresh(); QVERIFY(lit(true) > 100 && lit(true) > lit(false) * 9 / 10);
    }
    void aLayoutOfItsOwnWithoutAScreen()
    {
        Bench b;
        StageLayoutSpec l; l.background = ProColor(0, 0, 1); b.picture->setScreen({}); b.picture->setLayout(l); b.picture->refresh();
        QVERIFY(b.pixels().at(960, 540).b > 0.95);
        b.picture->setLayout(std::nullopt); b.picture->setScreen(b.place.screen()); b.picture->refresh(); QVERIFY(b.pixels().at(960, 540).b < 0.05);
    }
};
AMVON_TEST(StageTests)
#include "OutputTests.moc"
