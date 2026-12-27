#include "../Render/Bench.h"
#include "Render/OutputNodes.h"
#include "Screens/Outputs/OutputSurface.h"

using namespace amvon;
using namespace amvon::tests;

namespace {
/// One output with everything that happens to its picture.
struct Shown {
    Place place;
    FrameRenderer frames;
    std::unique_ptr<OutputSurface> surface;
    double now = steadySeconds();
    explicit Shown(const ProSlide &s, const std::function<void(OutputPlan::Item &)> &change = {}, const QSize &size = {192, 108}) : frames(size)
    {
        place.live.setSlideTransition({Transition::Kind::Cut, 0});
        LiveSlide l; l.cueID = QStringLiteral("x"); l.slide = s; place.live.setSlide(l);
        OutputPlan::Item i; i.key = {place.screen(), 0}; i.title = QStringLiteral("A"); i.size = {1920, 1080};
        if (change) change(i);
        surface = std::make_unique<OutputSurface>(i, frames.root());
        surface->refresh();
        pixels();
    }
    Pixels pixels(double after = 0) { return {frames.image(now + after)}; }
};
ProSlide halves() { return makeSlide({colorBox({0, 0, 960, 1080}, red), colorBox({960, 0, 960, 1080}, green)}); }
QString words(const ProColor &c) { return QStringLiteral("%1 %2 %3 %4").arg(c.r).arg(c.g).arg(c.b).arg(c.a); }
}
#define SEEN(condition, color) QVERIFY2(condition, qPrintable(words(color)))

/// The picture of an output on its way to the wall.
class OutputTests : public QObject {
    Q_OBJECT
private slots:
    void cornerPinMovesEachCorner()
    {
        const QSizeF size(1000, 500);
        const QList<ProSize> o{{0.1, 0.2}, {-0.1, 0}, {0, -0.1}, {0.05, 0}};
        const auto m = geometry::cornerPin(o, size);
        for (const auto &[from, to] : {std::pair(QPointF(0, 0), QPointF(100, 100)), std::pair(QPointF(1000, 0), QPointF(900, 0)), std::pair(QPointF(1000, 500), QPointF(1000, 450)), std::pair(QPointF(0, 500), QPointF(50, 500))}) {
            const auto p = m.map(from);
            QVERIFY(near(p.x(), to.x(), 1e-6) && near(p.y(), to.y(), 1e-6));
        }
        QVERIFY(geometry::cornerPin({{0, 0}, {0, 0}, {0, 0}, {0, 0}}, size).isIdentity());
    }
    void theUsualOutputIsDrawnDirectly()
    {
        Shown s(halves()); QVERIFY(!s.surface->isFinished());
        const auto direct = s.pixels();
        SEEN(direct.at(400, 500).r > 0.95, direct.at(400, 500));
        // A correction that changes next to nothing gives the same picture by the other way.
        Shown t(halves(), [](OutputPlan::Item &i) { i.target.black = 1e-9; }); QVERIFY(t.surface->isFinished());
        const auto other = t.pixels();
        for (int y = 0; y < 108; y += 7) for (int x = 0; x < 192; x += 7) { const auto a = direct.image.pixelColor(x, y), b = other.image.pixelColor(x, y); QVERIFY2(qAbs(a.red() - b.red()) <= 1 && qAbs(a.green() - b.green()) <= 1 && qAbs(a.blue() - b.blue()) <= 1, qPrintable(a.name() + b.name())); }
    }
    void cornerPinReachesThePicture()
    {
        Shown s(makeSlide({}, red), [](OutputPlan::Item &i) { i.target.cornersEnabled = true; i.target.corners = {{0.25, 0.25}, {0, 0}, {0, 0}, {0, 0}}; });
        const auto p = s.pixels();
        SEEN(p.at(100, 60).r < 0.05, p.at(100, 60)); SEEN(p.at(1800, 100).r > 0.9, p.at(1800, 100)); SEEN(p.at(960, 800).r > 0.9, p.at(960, 800));
    }
    void perspectiveIsTrue()
    {
        // The middle of the picture lies where the diagonals of the bent picture cross.
        const QList<ProSize> o{{0.2, 0.1}, {0, 0}, {0, 0}, {0, 0}};
        Shown s(makeSlide({colorBox({950, 0, 20, 1080}, red), colorBox({0, 530, 1920, 20}, green)}), [&](OutputPlan::Item &i) { i.target.cornersEnabled = true; i.target.corners = o; }, {960, 540});
        const auto m = geometry::cornerPin(o, {1920, 1080}).map(QPointF(960, 540));
        const auto p = s.pixels();
        const auto c = p.at(m.x(), m.y()); SEEN(c.r + c.g > 0.7, c);
        const auto q = geometry::cornerPin(o, {1920, 1080}).map(QPointF(960, 200)); SEEN(p.at(q.x(), q.y()).r > 0.7, p.at(q.x(), q.y()));
        const auto far = geometry::cornerPin(o, {1920, 1080}).map(QPointF(200, 540)); SEEN(p.at(far.x(), far.y()).g > 0.7, p.at(far.x(), far.y()));
    }
    void gridShowsOnePart()
    {
        Shown s(halves(), [](OutputPlan::Item &i) { i.region = QRectF(0.5, 0, 0.5, 1); }, {96, 108});
        const auto p = s.pixels(); SEEN(p.at(30, 500).g > 0.9, p.at(30, 500)); SEEN(p.at(1800, 500).g > 0.9, p.at(1800, 500));
    }
    void otherShapesGetBlackBars()
    {
        Shown s(makeSlide({}, red), {}, {120, 120});
        const auto p = s.pixels(); SEEN(p.at(960, 40).r < 0.05 && p.at(960, 40).a > 0.99, p.at(960, 40)); SEEN(p.at(960, 540).r > 0.9, p.at(960, 540));
    }
    void blendedEdgesAddUp()
    {
        const auto white = makeSlide({}, ProColor::white());
        Shown a(white, [](OutputPlan::Item &i) { i.blend.right = 0.5; }), b(white, [](OutputPlan::Item &i) { i.blend.left = 0.5; });
        const auto p = a.pixels(), q = b.pixels();
        for (double x = 60; x < 960; x += 100) { // the same spot on the wall, lit by both projectors
            const double light = std::pow(p.at(960 + x, 540).r, 2.2) + std::pow(q.at(x, 540).r, 2.2);
            QVERIFY2(near(light, 1, 0.03), qPrintable(QStringLiteral("%1 at %2").arg(light).arg(x)));
        }
    }
    void colourCorrection()
    {
        const auto grey = makeSlide({}, ProColor(0.5, 0.5, 0.5));
        // Half the light of mid grey looks like 0.36, not like 0.25.
        const auto less = Shown(grey, [](OutputPlan::Item &i) { i.target.red = -0.5; }).pixels().at(960, 540); SEEN(near(less.r, 0.36, 0.02) && near(less.g, 0.5, 0.01), less);
        const auto lifted = Shown(makeSlide({}), [](OutputPlan::Item &i) { i.target.black = 1; }).pixels().at(960, 540); SEEN(near(lifted.r, 0.25, 0.02), lifted);
        const auto brighter = Shown(grey, [](OutputPlan::Item &i) { i.target.gamma = 1; }).pixels().at(960, 540); SEEN(near(brighter.g, 0.707, 0.03), brighter);
    }
    void keyIsWhiteWhereThereIsAPicture()
    {
        Shown s(makeSlide({colorBox({0, 0, 960, 1080}, red)}), [](OutputPlan::Item &i) { i.target.alphaKey = true; });
        const auto on = s.pixels().at(480, 540), off = s.pixels().at(1440, 540);
        SEEN(on.r > 0.95 && on.g > 0.95 && on.b > 0.95, on); SEEN(off.r < 0.05 && off.g < 0.05 && off.a > 0.99, off);
    }
    void changesReachACorrectedOutput()
    {
        Shown s(makeSlide({}, red), [](OutputPlan::Item &i) { i.target.gamma = 0.1; });
        LiveSlide l = *s.place.live.slide(); l.stamp = QUuid::createUuid(); l.slide = makeSlide({}, green); s.place.live.setSlideTransition({Transition::Kind::Dissolve, 10}); s.place.live.setSlide(l);
        s.surface->refresh(true); s.pixels();
        const auto half = s.pixels(5).at(960, 540); SEEN(half.r > 0.3 && half.g > 0.3, half);
        const auto later = s.pixels(8).at(960, 540); SEEN(later.g > half.g + 0.1, later); // moved by the thread that draws, without another word from here
        auto i = s.surface->item(); i.target.gamma = 0; s.surface->setItem(i); QVERIFY(!s.surface->isFinished()); QVERIFY(s.pixels(11).at(960, 540).g > 0.95);
    }
    void delayedFramesComeOutInOrder()
    {
        for (const int delay : {1, 3, 60}) {
            geometry::DelayLine line(delay);
            QList<int> ring(line.places(), -1), shown;
            for (int n = 0; n < delay + 5; ++n) { const auto s = line.next(); ring[s.write] = n; shown.append(s.show ? ring[*s.show] : -1); }
            QCOMPARE(shown, QList<int>(delay, -1) + QList<int>({0, 1, 2, 3, 4}));
        }
    }
    void aDelayedOutputShowsWhatWas()
    {
        Shown s(makeSlide({}, red), [](OutputPlan::Item &i) { i.target.delayFrames = 3; });
        for (int i = 0; i < 5; ++i) s.pixels();
        QVERIFY(s.pixels().at(960, 540).r > 0.95);
        LiveSlide l = *s.place.live.slide(); l.stamp = QUuid::createUuid(); l.slide = makeSlide({}, green); s.place.live.setSlide(l); s.surface->refresh();
        QList<bool> isNew; for (int i = 0; i < 5; ++i) isNew.append(s.pixels().at(960, 540).g > 0.95);
        QCOMPARE(isNew, QList<bool>({false, false, false, true, true}));
    }
    void aTestPictureCoversEverything()
    {
        Shown s(makeSlide({}, red), [](OutputPlan::Item &i) { i.target.cornersEnabled = true; i.target.corners = {{0.25, 0}, {0, 0}, {0, 0}, {0, 0}}; });
        s.surface->setPattern(TestPattern::Green, true);
        SEEN(s.pixels().at(960, 540).g > 0.95, s.pixels().at(960, 540)); QVERIFY2(s.pixels().at(50, 100).g < 0.05, "bent like the picture");
        s.surface->setPattern(std::nullopt); QVERIFY(s.pixels().at(960, 540).r > 0.95);
    }
    void partsOfADisplayMeet()
    {
        const QRect display(1920, -100, 1366, 768);
        OutputTarget a, b, c; a.frame = {0, 0, 1.0 / 3, 1}; b.frame = {1.0 / 3, 0, 1.0 / 3, 1}; c.frame = {2.0 / 3, 0, 1.0 / 3, 1};
        const auto p = geometry::pixels(a, display), q = geometry::pixels(b, display), r = geometry::pixels(c, display);
        QCOMPARE(p.x(), 1920); QCOMPARE(q.x(), p.x() + p.width()); QCOMPARE(r.x(), q.x() + q.width()); QCOMPARE(r.x() + r.width(), 1920 + 1366); QCOMPARE(p.height(), 768);
        QCOMPARE(geometry::pixels(OutputTarget(), display), display);
    }
    void aPlainWindowKeepsItsShape()
    {
        const QMargins frame(8, 31, 8, 8);
        const auto wide = geometry::shaped(QRect(100, 100, 976, 700), frame, 16.0 / 9, true, false, false, {160, 90}); QCOMPARE(wide, QRect(100, 100, 976, 540 + 39));
        const auto left = geometry::shaped(QRect(100, 100, 976, 700), frame, 16.0 / 9, true, true, true, {160, 90}); QCOMPARE(left.right(), QRect(100, 100, 976, 700).right()); QCOMPARE(left.bottom(), QRect(100, 100, 976, 700).bottom());
        QCOMPARE(geometry::shaped(QRect(0, 0, 40, 40), frame, 16.0 / 9, false, false, false, {160, 90}).size(), QSize(160 + 16, 90 + 39));
    }
    void aScreenMayGetOtherProportions()
    {
        Place p; const auto size = [&](const ProSize &v) { p.ws.screens.edit([v](auto &l) { l[0].size = v; }); };
        size({720, 576}); auto slide = makeSlide({colorBox({0, 0, 720, 576}, red)}); slide.setSize({720, 576});
        p.live.setSlideTransition({Transition::Kind::Cut, 0}); LiveSlide l; l.cueID = QStringLiteral("a"); l.slide = slide; p.live.setSlide(l);
        FrameRenderer f({144, 108}); OutputPlan::Item i; i.key = {p.screen(), 0}; i.size = {720, 576};
        std::unique_ptr<OutputSurface> o(new OutputSurface(i, f.root())); o->refresh();
        // 5 : 4 in 4 : 3, bars at the sides
        auto image = f.image(steadySeconds()); QCOMPARE(image.pixelColor(12, 2), QColor(Qt::red)); QCOMPARE(image.pixelColor(12, 105), QColor(Qt::red)); QCOMPARE(image.pixelColor(2, 50), QColor(Qt::black));
        size({1920, 1080}); i.size = {1920, 1080}; o->setItem(i); o->refresh(); image = f.image(steadySeconds()); QCOMPARE(image.pixelColor(72, 5), QColor(Qt::black)); QCOMPARE(image.pixelColor(72, 50), QColor(Qt::red)); QCOMPARE(image.pixelColor(12, 50), QColor(Qt::black));
    }
};
AMVON_TEST(OutputTests)
#include "OutputTests.moc"
