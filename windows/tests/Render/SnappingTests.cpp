#include "Render/Snapping.h"
#include "Tests.h"

using namespace amvon;

/// What a dragged box holds on to, and the lines that show it.
class SnappingTests : public QObject {
    Q_OBJECT
    static constexpr QSizeF all{1920, 1080};
    using L = QList<double>;
private slots:
    void movingHoldsOnToTheMiddle()
    {
        const auto r = BoxMath::move({0, 0, 400, 200}, {757, 300}, Snapping(all), 10);
        QCOMPARE(r.frame, QRectF(760, 300, 400, 200));
        QCOMPARE(r.x, L{960});
        QVERIFY(r.y.isEmpty());
        // With nothing to hold on to it stays on whole points.
        QCOMPARE(BoxMath::move({0, 0, 400, 200}, {757.3, 0}, Snapping(all), 0).frame.x(), 757.0);
    }
    void everyLineTheBoxTouchesIsTold()
    {
        const auto r = BoxMath::move({30, 300, 1920, 200}, {-26, 140}, Snapping(all), 10);
        QCOMPARE(r.frame, QRectF(0, 440, 1920, 200));
        QCOMPARE(r.x, (L{0, 960, 1920}));
        QCOMPARE(r.y, L{540});
    }
    void otherBoxesPullToo()
    {
        const Snapping s(all, {{100, 100, 300, 200}});
        const auto r = BoxMath::move({700, 500, 300, 100}, {-596, 0}, s, 6);
        QCOMPARE(r.frame.x(), 100.0);
        QCOMPARE(r.x, (L{100, 250, 400}));
        QVERIFY(BoxMath::move({700, 500, 300, 100}, {-590, 0}, s, 6).x.isEmpty());
        // The nearest one wins.
        Snapping two(all); two.x = {100, 104};
        QCOMPARE(BoxMath::move({0, 0, 50, 50}, {103, 0}, two, 6).frame.x(), 104.0);
    }
    void aGridPullsOnlyWhereNoLineDoes()
    {
        QCOMPARE(Snapping::hold({47, 97, 147}, {500}, 50, 6).shift, 3.0);
        QVERIFY(Snapping::hold({47, 97, 147}, {500}, 50, 6).lines.isEmpty());
        QCOMPARE(Snapping::hold({47, 97, 147}, {150}, 50, 6).lines, L{150});
    }
    void resizingKeepsTheOtherEdge()
    {
        const Snapping s(all);
        QCOMPARE(BoxMath::resize({100, 100, 300, 200}, 0, {50, 20}, s, 0).frame, QRectF(150, 120, 250, 180));
        QCOMPARE(BoxMath::resize({100, 100, 300, 200}, 0, {5000, 0}, s, 0).frame.width(), 10.0); // never turns inside out
        QCOMPARE(BoxMath::resize({0, 0, 400, 200}, 4, {200, 0}, s, 0, true).frame, QRectF(0, 0, 600, 300));
        const auto r = BoxMath::resize({0, 0, 400, 200}, 3, {558, 40}, s, 8);
        QCOMPARE(r.frame, QRectF(0, 0, 960, 200));
        QCOMPARE(r.x, L{960});
        QVERIFY(r.y.isEmpty());
    }
    void aTurnedBoxGrowsAlongItsOwnSides()
    {
        // A quarter turn: down on the screen is to the right in the box. The other side stays where it is seen.
        const auto r = BoxMath::resize({800, 400, 400, 200}, 3, {0, 100}, Snapping(all), 0, false, 90).frame;
        QCOMPARE(r.size(), QSizeF(500, 200));
        QCOMPARE(r.center(), QPointF(1000, 550));
    }
    void fromThePageItLeavesTheBoxItselfOut()
    {
        const auto box = [](const char *id, double x) { return QVariantMap{{"id", QString(id)}, {"x", x}, {"y", 300.0}, {"width", 200.0}, {"height", 100.0}}; };
        const auto r = BoxMath::moved(box("a", 300), {3, 3}, all, {box("a", 300), box("b", 700)}, 6);
        QCOMPARE(r["frame"].toRectF(), QRectF(303, 300, 200, 100)); // not back to where it was, but in line with the other
        QCOMPARE(r["y"].toList(), (QVariantList{300.0, 350.0, 400.0}));
        QCOMPARE(BoxMath::resized(box("a", 300), 3, {198, 0}, all, {box("a", 300), box("b", 700)}, 6, false)["frame"].toRectF(), QRectF(300, 300, 400, 100));
    }
};
AMVON_TEST(SnappingTests)
#include "SnappingTests.moc"
