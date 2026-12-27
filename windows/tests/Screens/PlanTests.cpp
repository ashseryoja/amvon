#include "Room.h"
#include "Screens/Setup/BoxMath.h"

using namespace amvon;
using namespace amvon::tests;
using Type = ScreenSpec::Arrangement::Type;
using Kind = OutputTarget::Kind::Type;
using Problem = OutputPlan::Problem::Kind;

static ScreenSpec screen(const QString &name) { ScreenSpec s; s.name = name; return s; }

/// What stands behind the page “Screens”: arrangements, places and formats, without a display in sight.
class PlanTests : public QObject {
    Q_OBJECT
private slots:
    void gridAndBlendCoverTheWholeScreen()
    {
        auto s = screen("Wall");
        rearrange(s, {Type::Grid, 2, 3, 0});
        QCOMPARE(s.outputs.size(), 6);
        QCOMPARE(s.size, (ProSize{5760, 2160}));
        const auto part = regions(s)[4].region;
        QVERIFY(near(part.x(), 1.0 / 3, 1e-9) && near(part.y(), 0.5, 1e-9) && near(part.width(), 1.0 / 3, 1e-9) && near(part.height(), 0.5, 1e-9));
        rearrange(s, {});
        QCOMPARE(s.size, (ProSize{1920, 1080}));
        QCOMPARE(regions(s).size(), 1);
        QCOMPARE(s.outputs.size(), 6); // the others stay set up
        rearrange(s, {Type::EdgeBlend, 1, 1, 0.25});
        s.outputs = s.outputs.mid(0, 3);
        fill(s, {1920, 1080});
        QCOMPARE(s.size.width, 4800.0); // 3 × 1920 less 2 × 480
        const auto r = regions(s);
        QVERIFY(near(r[0].region.right() - r[1].region.left(), r[0].region.width() * 0.25, 1e-9));
        QVERIFY(near(r[2].region.right(), 1, 1e-9));
        QCOMPARE(r[0].blend, (OutputPlan::Blend{0, 0.25}));
        QCOMPARE(r[1].blend, (OutputPlan::Blend{0.25, 0.25}));
    }
    void partsOfADisplayCountFromTheTop()
    {
        OutputTarget t;
        t.frame = {0.5, 0, 0.5, 0.5};
        QCOMPARE(area(t, QRectF(100, 0, 1000, 800)), QRectF(600, 0, 500, 400));
    }
    void twoOutputsOnOnePlaceAreReported()
    {
        auto a = screen("A"), b = screen("B");
        assign(a.outputs[0], projector());
        assign(b.outputs[0], projector());
        const auto p = OutputPlan::make({a, b}, {projector()}, true, true).problems;
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].kind, Problem::Taken);
        QCOMPARE(p[0].name, "A");
    }
    void theOperatorsDisplayIsAsked()
    {
        auto s = screen("A");
        assign(s.outputs[0], builtIn());
        const auto busy = OutputPlan::make({s}, {builtIn()}, true, false, {1});
        QVERIFY(busy.items.isEmpty());
        QCOMPARE(busy.problems[0].kind, Problem::CoversOperator);
        QCOMPARE(OutputPlan::make({s}, {builtIn()}, true, false, {1}, {1}).items.size(), 1);
    }
    void aDisplayIsFoundAgain()
    {
        OutputTarget t;
        assign(t, projector());
        auto moved = projector(), twin = projector();
        moved.id = 9;
        twin.id = 2; twin.uuid = QStringLiteral("C");
        QCOMPARE(displayOf(t, {builtIn(), twin, moved})->id, 9u); // the permanent name counts, not the number
        QVERIFY(!displayOf(t, {builtIn()}));
    }
    void aScreenTakesTheSizeOfItsOutput()
    {
        auto s = screen("A");
        send(s, 0, Destination::ndi(SignalFormat::all().last(), "x"));
        QCOMPARE(s.size, (ProSize{3840, 2160}));
        QCOMPARE(s.outputs[0].kind.type, Kind::NDI);
        QCOMPARE(s.outputs[0].ndi->rate(), 60.0);
        s.outputs[0].ndi->sendsSound = true;
        send(s, 0, Destination::ndi(SignalFormat::all().first(), "x"));
        QCOMPARE(s.size, (ProSize{1280, 720}));
        QCOMPARE(s.outputs[0].ndi->rateN, 50);
        QVERIFY(s.outputs[0].ndi->sendsSound); // another format keeps the other settings
        send(s, 0, Destination::to(builtIn()));
        QCOMPARE(s.size, (ProSize{3024, 1964}));
        QCOMPARE(s.outputs[0].displayUUID, "A");
        s.outputs[0].frame = cell(DisplayPart::Halves, 1);
        fit(s, 0, builtIn());
        QCOMPARE(s.size, (ProSize{1512, 1964}));
        rearrange(s, {Type::Grid, 1, 2, 0});
        s.outputs[0].frame = cell(DisplayPart::Full, 0);
        send(s, 0, Destination::to(projector()));
        QCOMPARE(s.size, (ProSize{3840, 1080})); // two of them side by side
        send(s, 1, Destination::nowhere());
        send(s, 7, Destination::window());
        QCOMPARE(s.size, (ProSize{3840, 1080}));
        QCOMPARE(s.outputs[1].kind.type, Kind::None);
    }
    void partsOfADisplayAreRecognised()
    {
        for (const auto p : {DisplayPart::Full, DisplayPart::Halves, DisplayPart::Quarters, DisplayPart::Thirds})
            for (int i = 0; i < grid(p).width() * grid(p).height(); ++i) QCOMPARE(partOf(cell(p, i)), (FoundPart{p, i}));
        QCOMPARE(partOf({0.1, 0, 0.5, 1}).part, DisplayPart::Own);
    }
    void movingSnapsToTheMiddle()
    {
        using setup::BoxMath;
        const QSizeF all(1920, 1080);
        const auto r = BoxMath::move(QRectF(0, 0, 400, 200), {757, 300}, all, 10);
        QCOMPARE(r.frame, QRectF(760, 300, 400, 200));
        QCOMPARE(r.x, 960.0);
        QVERIFY(!r.y);
        QCOMPARE(BoxMath::move(QRectF(0, 0, 400, 200), {757, 0}, all, 0).frame.x(), 757.0);
        QCOMPARE(BoxMath::moved(QRectF(0, 0, 400, 200), {757, 300}, all, 10).keys(), QStringList({"frame", "x"}));
    }
    void resizingKeepsTheOtherEdge()
    {
        using setup::BoxMath;
        const QSizeF all(1920, 1080);
        QCOMPARE(BoxMath::resize(QRectF(100, 100, 300, 200), 0, {50, 20}, all, 0), QRectF(150, 120, 250, 180));
        QCOMPARE(BoxMath::resize(QRectF(100, 100, 300, 200), 0, {5000, 0}, all, 0).width(), 10.0); // never turns inside out
        QCOMPARE(BoxMath::resize(QRectF(0, 0, 400, 200), 4, {200, 0}, all, 0, true), QRectF(0, 0, 600, 300));
        QCOMPARE(BoxMath::resize(QRectF(0, 0, 400, 200), 3, {558, 40}, all, 8), QRectF(0, 0, 960, 200)); // holds on to the middle
    }
};
AMVON_TEST(PlanTests)
#include "PlanTests.moc"
