#include "Desk.h"
#include "Core/WindowUndo.h"
#include <QGuiApplication>
#include <QScopeGuard>
#include "Render/LiveValues.h"
#include <cmath>

using namespace amvon;
using namespace amvon::tests;

class PagesTests : public QObject {
    Q_OBJECT
    static void withEverything(Room &r)
    {
        const auto ref = theme(r.ws);
        r.model.masks()->addRound();
        const auto id = r.place.screen();
        r.looks.editLive([&](LookSpec &l) { auto s = l.screen(id); s.theme = ref; s.mask = r.ws.masks.items()[0].id; l.screens.insert(id, s); });
        auto *d = r.context.documents()->document(song(r.ws));
        r.context.documents()->setCurrent(d);
        r.context.commands()->show(d->sequence()[0].cue.id(), d);
        r.model.addScreen(true, Destination::ndi(SignalFormat::usual(), "Amvon"));
        r.model.addScreen(false, Destination::to(projector()), {ScreenSpec::Arrangement::Type::Grid, 1, 2, 0});
    }
private slots:
    void everyPageOpensWithoutComplaints_data()
    {
        QTest::addColumn<QString>("section"); QTest::addColumn<QString>("tab"); QTest::addColumn<bool>("full"); QTest::addColumn<bool>("small");
        for (const int i : {0, 1, 2}) {
            const bool full = i != 1, small = i == 2;
            const QByteArray end = i == 0 ? "" : i == 1 ? ", nothing there" : ", smallest window";
            for (const auto *s : {"looks", "stage", "masks"}) QTest::newRow(s + end) << QString(s) << "hardware" << full << small;
            for (const auto *t : {"hardware", "colour", "corners", "alpha"}) QTest::newRow(t + end) << "screens" << QString(t) << full << small;
        }
    }
    void everyPageOpensWithoutComplaints()
    {
        QFETCH(QString, section); QFETCH(QString, tab); QFETCH(bool, full); QFETCH(bool, small);
        Desk d(section, [&](Room &r) {
            if (full) withEverything(r); else { r.ws.stageLayouts.set({}); r.ws.screens.set({}); }
            r.model.screens()->setTab(tab);
            if (full) r.model.screens()->put("cornersEnabled", true);
        }, small ? QSize(904, 452) : QSize(984, 632));
        QVERIFY(d.page);
        const auto look = [&] {
            QCOMPARE(d.warnings, QStringList());
            for (auto *i : d.visible()) {
                // Everything the keyboard reaches has a name for screen readers.
                if (i->activeFocusOnTab() && i->isEnabled()) QVERIFY2(!Desk::nameOf(i).isEmpty(), qPrintable(QString::fromLatin1(i->metaObject()->className()) + " at " + QString::number(d.centre(i).x()) + ", " + QString::number(d.centre(i).y())));
                // Names people gave may be shortened in the middle, our own words not at all.
                if (i->property("truncated").toBool() && i->property("elide").toInt() != Qt::ElideMiddle) QFAIL(qPrintable("cut off: " + i->property("text").toString() + ", " + QString::number(i->width()) + " of " + QString::number(i->implicitWidth())));
            }
        };
        look();
        if (!full) return;
        // The same with a part of a mask or a box of a layout chosen.
        if (section == "masks") d.r.model.masks()->choosePart(d.r.model.masks()->boxes()->at(0)["id"].toString());
        if (section == "stage") d.r.model.stage()->chooseBox(d.r.model.stage()->boxes()->at(0)["id"].toString());
        if (section == "screens") { d.r.pick("output", "2. Projector, " + projector().summary()); d.r.pick("part", title(DisplayPart::Quarters)); d.settle(); look(); d.r.pick("part", title(DisplayPart::Own)); }
        d.settle();
        look();
    }
    void addsAScreenWithTheMouse()
    {
        Desk d;
        const auto n = d.r.ws.screens.items().size();
        QVERIFY(d.click("Add an audience screen")); d.fade();
        QVERIFY(d.click("Grid")); d.fade();
        QCOMPARE(d.r.ws.screens.items().size(), n + 1);
        QCOMPARE(d.r.model.screens()->screen()["arrangement"].toString(), "grid");
        QVERIFY(d.click("Output 2, No output"));
        QCOMPARE(d.r.model.screens()->output(), 1);
        QVERIFY(d.click("More")); // one more row
        QCOMPARE(d.r.model.screens()->outputs()->count(), 4);
        QCOMPARE(d.warnings, QStringList());
    }
    void menusWithinMenusOpen()
    {
        Desk d;
        QVERIFY(d.click("Add a stage screen")); d.fade();
        QVERIFY(d.click("NDI signal")); d.fade();
        QVERIFY(d.click(SignalFormat::usual().title)); d.fade();
        const auto s = d.r.ws.screens.items().last();
        QVERIFY(s.isStage && isNDI(s.outputs[0]));
        QCOMPARE(d.warnings, QStringList());
    }
    void namesAreTyped()
    {
        Desk d;
        QVERIFY(d.click("Name"));
        d.key(Qt::Key_A, Qt::ControlModifier);
        d.type("Balcony");
        d.key(Qt::Key_Return, {}, "\r");
        QCOMPARE(d.r.screen(0).name, "Balcony");
        d.type("xx");
        d.key(Qt::Key_Escape);
        QCOMPARE(d.r.screen(0).name, "Balcony");
    }
    void listsFollowTheKeyboardAndWhatIsDeletedComesBack()
    {
        Desk d("screens", [](Room &r) { r.model.addScreen(false); r.model.addScreen(false); r.model.screens()->choose(text(r.screen(0).id)); });
        const auto names = column(d.r.model.screens()->audience(), "name");
        QVERIFY(d.click(names[0]));
        d.key(Qt::Key_Down);
        d.key(Qt::Key_Down);
        QCOMPARE(d.r.model.screens()->screen()["name"].toString(), names[2]);
        d.key(Qt::Key_Down); // on to the stage screens
        QVERIFY(d.r.model.screens()->screen()["isStage"].toBool());
        d.key(Qt::Key_Up);
        d.key(Qt::Key_Delete);
        QCOMPARE(column(d.r.model.screens()->audience(), "name"), names.mid(0, 2));
        QCOMPARE(d.r.model.screens()->screen()["name"].toString(), names[1]); // the neighbour, not the first one
        WindowUndo::front = [&] { return &d.window; };
        const auto done = qScopeGuard([] { WindowUndo::front = [] { return QGuiApplication::focusWindow(); }; });
        auto *ui = d.r.context.ui();
        QVERIFY(ui->trigger("Ctrl+Z", false));
        QCOMPARE(column(d.r.model.screens()->audience(), "name"), names);
        QVERIFY(ui->trigger("Ctrl+Y", false));
        QCOMPARE(d.r.model.screens()->audience()->count(), 2);
        QVERIFY(ui->trigger("Ctrl+Z", false) && ui->trigger("Ctrl+Z", false)); // the rest was made by hand; still nothing of the open song
        QCOMPARE(d.warnings, QStringList());
    }
    void whatIsOnAirIsAskedAbout()
    {
        Desk d("masks", [](Room &r) {
            r.ws.screens.edit([](auto &l) { assign(l[0].outputs[0], projector()); });
            r.model.masks()->addRound();
            r.model.masks()->use(text(r.screen(0).id), true);
            r.context.live()->setAudienceEnabled(true);
            r.outputs.apply();
        });
        const QString name = d.r.ws.masks.items()[0].name;
        QVERIFY(d.click(name));
        d.key(Qt::Key_Delete); d.fade();
        QVERIFY(d.click("Cancel")); d.fade();
        QCOMPARE(d.r.ws.masks.items().size(), 1);
        d.key(Qt::Key_Delete); d.fade();
        QVERIFY(d.click("Delete")); d.fade();
        QVERIFY(d.r.ws.masks.items().isEmpty());
        QCOMPARE(d.warnings, QStringList());
    }
    void rowsAreDraggedIntoAnotherOrder()
    {
        Desk d("masks", [](Room &r) { for (int i = 0; i < 3; ++i) r.model.masks()->addEmpty(); });
        const auto now = [&] { return column(d.r.model.masks()->masks(), "name"); };
        const auto names = now();
        auto *first = d.find(names[0]), *last = d.find(names[2]);
        QVERIFY(first && last);
        d.drag(d.centre(first), d.centre(last) - d.centre(first) + QPointF(0, 8));
        QCOMPARE(now(), QStringList({names[1], names[2], names[0]}));
        d.drag(d.centre(d.find(names[0])), d.centre(d.find(names[1])) - d.centre(d.find(names[0])) - QPointF(0, 8));
        QCOMPARE(now(), names);
        QCOMPARE(d.warnings, QStringList());
    }
    void switchesTurnTheScreensOn()
    {
        Desk d;
        QVERIFY(!d.r.place.live.audienceEnabled());
        QVERIFY(d.click("Turn audience on"));
        QVERIFY(d.r.place.live.audienceEnabled());
        QVERIFY(d.click("Turn audience off"));
        QVERIFY(!d.r.place.live.audienceEnabled());
    }
    void cornersAreDragged()
    {
        Desk d("screens", [](Room &r) { r.model.screens()->setTab("corners"); r.model.screens()->put("cornersEnabled", true); });
        auto *corner = d.find("Top left corner");
        QVERIFY(corner);
        d.click(d.centre(corner) + QPointF(5, 5)); // a click bends nothing, wherever it lands on the handle
        QCOMPARE(d.r.screen(0).outputs[0].corners, OutputTarget().corners);
        d.drag(d.centre(corner), {30, 20});
        const auto c = d.r.screen(0).outputs[0].corners;
        QVERIFY(c[0].width > 0.05 && c[0].width < 0.2 && c[0].height > 0.05 && c[0].height < 0.25);
        QCOMPARE(c[1], (ProSize{0, 0}));
        const double before = c[0].width;
        d.key(Qt::Key_Right, Qt::ShiftModifier);
        QVERIFY(near(d.r.screen(0).outputs[0].corners[0].width, before + 10 / d.r.screen(0).size.width, 1e-4));
        QVERIFY(d.click("Reset"));
        QCOMPARE(d.r.screen(0).outputs[0].corners, OutputTarget().corners);
    }
    void picturesShowWhatLeavesTheOutput()
    {
        // Two projectors beside each other, all white: the pictures tell what each of them really gets.
        Desk d("screens", [](Room &r) { r.pick("arrangement", "Edge blend"); r.model.screens()->put("overlap", 0.4); r.outputs.setPattern(TestPattern::White, r.screen(0).id); });
        auto *first = d.find("Output 1, No output"), *second = d.find("Output 2, No output");
        QVERIFY(first && second);
        const auto light = [&](QQuickItem *i, double x, double y) { const auto p = i->mapToScene(QPointF(i->width() * x, i->height() * y)); const auto g = d.draw(); const double k = g.width() / 984.0; return g.pixelColor(int(p.x() * k), int(p.y() * k)).lightnessF(); };
        QTRY_VERIFY_WITH_TIMEOUT(light(first, 0.3, 0.4) > 0.95, 3000);
        QVERIFY(light(first, 0.95, 0.4) < light(first, 0.7, 0.4)); // fades where the other one begins
        QVERIFY(light(second, 0.9, 0.4) > 0.95);
        QVERIFY(light(second, 0.997, 0.005) < 0.3); // round corners
        d.r.model.screens()->put("cornersEnabled", true);
        d.r.model.screens()->moveCorner(0, 0.3, 0.3);
        d.settle();
        QVERIFY(light(first, 0.05, 0.1) < 0.1); // the corner has moved inwards
        QVERIFY(light(first, 0.45, 0.6) > 0.95);
        d.r.model.screens()->resetCorners();
        d.r.model.screens()->put("red", -1);
        d.settle();
        const auto p = first->mapToScene(QPointF(first->width() * 0.3, first->height() * 0.4));
        const auto g = d.draw();
        const auto c = g.pixelColor((p * (g.width() / 984.0)).toPoint());
        QVERIFY(c.red() < c.green() - 60);
        d.r.outputs.setPattern(std::nullopt, d.r.screen(0).id);
        d.settle();
        QVERIFY(light(first, 0.3, 0.4) < 0.1);
        QCOMPARE(d.warnings, QStringList());
    }
    void looksAreSwitchedCellByCell()
    {
        Desk d("looks");
        const auto id = d.r.place.screen();
        const QString cell = "Props on " + d.r.screen(0).name;
        QVERIFY(d.click(cell));
        QVERIFY(!d.r.shownOn(id).layers.contains(OutputLayer::Props));
        d.find(cell)->forceActiveFocus(Qt::TabFocusReason);
        d.key(Qt::Key_Space, {}, " ");
        QVERIFY(d.r.shownOn(id).layers.contains(OutputLayer::Props));
        d.key(Qt::Key_Space, {}, " ");
        QVERIFY(d.click("Save"));
        QVERIFY(!d.r.ws.looks.items()[0].screen(id).layers.contains(OutputLayer::Props));
        QVERIFY(d.click("New Look"));
        QCOMPARE(d.r.ws.looks.items().size(), 2);
        QVERIFY(d.click("Make live"));
        QCOMPARE(d.r.place.live.look(), d.r.ws.looks.items()[1].id);
        QVERIFY(d.click("Mask on " + d.r.screen(0).name)); d.fade(); // no masks yet: the menu says None and leads to them
        d.key(Qt::Key_Escape); d.fade();
        QCOMPARE(d.warnings, QStringList());
    }
    void aNewLookGetsAName()
    {
        Desk d("looks", [](Room &r) { r.model.looks()->toggle(text(r.place.screen()), "media"); });
        QVERIFY(d.r.pick("lookMore", "Save as a new Look…")); d.fade();
        d.key(Qt::Key_A, Qt::ControlModifier);
        d.type("Talk");
        d.key(Qt::Key_Return, {}, "\r"); d.fade();
        QCOMPARE(column(d.r.model.looks()->presets(), "name"), QStringList({"Default", "Talk"}));
        QVERIFY(!d.r.looks.isEdited());
        QCOMPARE(d.warnings, QStringList());
    }
    void boxesMoveWithMouseAndKeys()
    {
        Desk d("stage");
        auto *p = d.r.model.stage();
        auto *box = d.find("Words now");
        QVERIFY(box);
        const auto at = d.centre(box);
        d.click(at);
        QCOMPARE(p->box()["title"].toString(), "Words now");
        const double y = p->box()["y"].toDouble(), h = p->box()["height"].toDouble();
        d.drag(at, {0, 40}, Qt::ControlModifier); // Ctrl: holds on to nothing
        QVERIFY(p->box()["y"].toDouble() > y + 60);
        QCOMPARE(p->box()["height"].toDouble(), h);
        const double x = p->box()["x"].toDouble();
        d.key(Qt::Key_Left);
        d.key(Qt::Key_Left, Qt::ShiftModifier);
        QCOMPARE(p->box()["x"].toDouble(), x - 11);
        d.key(Qt::Key_Tab);
        QVERIFY(p->box()["title"].toString() != "Words now");
        d.key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(p->box()["title"].toString(), "Words now");
        const auto n = p->boxes()->count();
        d.key(Qt::Key_Delete);
        QCOMPARE(p->boxes()->count(), n - 1);
        QVERIFY(p->box().isEmpty());
        QCOMPARE(d.warnings, QStringList());
    }
    void boxesHaveEightHandles()
    {
        Desk d("stage");
        auto *p = d.r.model.stage();
        const auto at = d.centre(d.find("Words now"));
        d.click(at);
        auto *box = d.find("Words now");
        const double w = p->box()["width"].toDouble(), x = p->box()["x"].toDouble(), k = box->width() / w;
        d.drag(box->mapToScene(QPointF(box->width(), box->height())), {-50, -20}, Qt::ControlModifier);
        QVERIFY(near(p->box()["width"].toDouble(), w - 50 / k, 3));
        QCOMPARE(p->box()["x"].toDouble(), x);
    }
    void limitsOfTheSizeAreHandlesOnALine()
    {
        Desk d("stage");
        auto *p = d.r.model.stage();
        p->chooseBox(p->boxes()->at(1)["id"].toString());
        p->setFit({{"fills", true}}); p->setFit({{"smallest", 100}}); p->setFit({{"largest", 200}}); d.fade();
        d.drag(d.centre(d.find("Biggest size: 200")), {500, 0}); // to the end: no limit
        QVERIFY(p->box()["fit"].toMap()["largest"].isNull());
        d.drag(d.centre(d.find("Smallest size: 100")), {20, 0});
        const double v = p->box()["fit"].toMap()["smallest"].toDouble();
        QVERIFY(v > 115 && v < 150);
        d.find("Smallest size: " + QString::number(v))->forceActiveFocus(Qt::TabFocusReason);
        d.key(Qt::Key_Right);
        QCOMPARE(p->box()["fit"].toMap()["smallest"].toDouble(), v + 5);
        QVERIFY(d.click("Fixed size")); d.fade();
        QVERIFY(!p->box()["fit"].toMap()["fills"].toBool());
        QCOMPARE(d.warnings, QStringList());
    }
    void typedWordsReachTheLayout()
    {
        Desk d("stage");
        QVERIFY(d.r.pick("newBox", "Typed text")); d.settle();
        QVERIFY(d.click("Text"));
        d.key(Qt::Key_A, Qt::ControlModifier);
        d.type("Hello");
        QCOMPARE(d.r.model.stage()->box()["text"].toString(), "Hello");
        QCOMPARE(d.warnings, QStringList());
    }
    void aFontIsFoundByItsName()
    {
        Desk d("stage");
        d.click(d.centre(d.find("Words now")));
        const auto fonts = setup::StagePage::families();
        if (fonts.size() < 5) QSKIP("hardly any fonts here");
        const QString want = fonts[fonts.size() / 2];
        QVERIFY(d.click("Font")); d.fade();
        d.type(want);
        d.key(Qt::Key_Return, {}, "\r"); d.fade();
        QVERIFY(d.r.model.stage()->box()["family"].toString().startsWith(want.left(3)));
        QCOMPARE(d.warnings, QStringList());
    }
    void masksAreMadeAndUsed()
    {
        Desk d("masks");
        QVERIFY(d.click("Round opening"));
        QCOMPARE(d.r.ws.masks.items().size(), 1);
        QVERIFY(d.click(d.r.screen(0).name));
        QCOMPARE(d.r.shownOn(d.r.place.screen()).mask, d.r.ws.masks.items()[0].id);
        QVERIFY(d.click(d.r.model.masks()->parts()->at(0)["name"].toString()));
        QCOMPARE(d.r.model.masks()->part()["kind"].toString(), "Opening");
        d.settle();
        QVERIFY(d.click("Cover the whole screen"));
        QCOMPARE(d.r.model.masks()->part()["width"].toDouble(), 1920.0);
        QCOMPARE(d.warnings, QStringList());
    }
    void pagesTurnWithTheButtonsAbove()
    {
        Desk d;
        QVERIFY(d.click("Stage layouts"));
        QCOMPARE(d.r.model.section(), "stage");
        QCOMPARE(d.warnings, QStringList());
    }
};
AMVON_TEST(PagesTests)
#include "PagesTests.moc"
