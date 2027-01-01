#include "Desk.h"
#include "LiveTools/Edits.h"

using namespace amvon;
using TC = Command::TimerCommand;

/// The pages themselves: that they open without a complaint, and that clicks and typing do what they say.
class PageTests : public QObject {
    Q_OBJECT
    static void some(Bench &b)
    {
        b.add(Kind::countdown(300));
        b.add(Kind::until(12 * 3600));
        b.add(Kind::elapsed(0));
        b.prop(QStringLiteral("One"));
        const auto two = b.prop(QStringLiteral("Two"));
        b.ws().props.editItem(two, [](PropSpec &p) { p.slide = propArt::shape(propArt::allShapes[1], ProSize(1920, 1080)).raw.encoded(); });
        const auto a = b.macro(QStringLiteral("First"), {Command::clear(OutputLayer::Props), Command::prop(two, true)});
        b.macro(QStringLiteral("Second"), {call(a)});
    }
private slots:
    void openWithoutComplaints_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("section");
        for (const char *f : {"TimersPanel", "PropsPanel", "MacrosPanel", "ProblemBadge", "SettingsPage", "TimerLook"}) QTest::newRow(f) << QString::fromLatin1(f) << QString();
        for (const char *f : {"timers", "props", "macros"}) QTest::newRow(f) << QStringLiteral("ToolsWindow") << QString::fromLatin1(f);
    }
    void openWithoutComplaints()
    {
        QFETCH(QString, file);
        QFETCH(QString, section);
        for (const bool isFull : {true, false}) {
            Desk d(file, section.isEmpty() ? QSize(340, 700) : QSize(984, 632), [&](Bench &b) { if (isFull) some(b); b.tools->setSectionName(section); });
            QCOMPARE(d.warnings, QStringList());
        }
    }
    void timersRunFromTheirCards()
    {
        Desk d(QStringLiteral("TimersPanel"), {340, 620}, some);
        const auto id = d.b.ws().timers.items()[0].id;
        QVERIFY(d.click(QStringLiteral("Start Timer 1")));
        QCOMPARE(d.b.phase(id), TimerRun::Phase::Running);
        d.b.pass(10);
        d.settle();
        QCOMPARE(d.b.text(id), QStringLiteral("4:50"));
        QVERIFY(d.click(QStringLiteral("One minute more")));
        QCOMPARE(d.b.text(id), QStringLiteral("5:50"));
        QVERIFY(d.click(QStringLiteral("Stop Timer 1")));
        QCOMPARE(d.b.phase(id), TimerRun::Phase::Paused);
        QVERIFY(d.click(QStringLiteral("Reset Timer 1")));
        QCOMPARE(d.b.text(id), QStringLiteral("5:00"));
        // A click on the card shows it on the screen, another one takes it away.
        QVERIFY(d.click(QStringLiteral("Timer 1")));
        QVERIFY(d.b.live().shownTimer() && d.b.live().shownTimer()->id == id);
        QVERIFY(d.click(QStringLiteral("Timer 1")));
        QVERIFY(!d.b.live().shownTimer());
        QVERIFY(d.click(QStringLiteral("Start all timers")));
        QVERIFY(d.b.tools->allRunning());
        QCOMPARE(d.warnings, QStringList());
    }
    void entriesAreDraggedIntoANewOrder()
    {
        Desk d(QStringLiteral("TimersPanel"), {340, 620}, some);
        auto names = [&] { QStringList r; for (const auto &t : d.b.ws().timers.items()) r.append(t.name); return r; };
        const auto first = d.centre(d.find(QStringLiteral("Timer 1"))) - QPointF(100, 0), third = d.centre(d.find(QStringLiteral("Timer 3")));
        // Onto its upper half: it goes above.
        d.drag(first, QPointF(0, third.y() - first.y() - 12));
        QCOMPARE(names(), (QStringList{QStringLiteral("Timer 2"), QStringLiteral("Timer 1"), QStringLiteral("Timer 3")}));
        QVERIFY(!d.b.live().shownTimer()); // A drag is no click.
        // Under the last one: to the end.
        d.drag(first, QPointF(0, third.y() - first.y() + 60));
        QCOMPARE(names(), (QStringList{QStringLiteral("Timer 1"), QStringLiteral("Timer 3"), QStringLiteral("Timer 2")}));
        QCOMPARE(d.warnings, QStringList());
    }
    void aNewTimerIsAddedWithReturn()
    {
        Desk d(QStringLiteral("TimersPanel"), {500, 620});
        QVERIFY(d.click(QStringLiteral("Add timer")));
        d.fade();
        d.type(QStringLiteral("Sermon"));
        d.key(Qt::Key_Return);
        const auto &l = d.b.ws().timers.items();
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].name, QStringLiteral("Sermon"));
        QCOMPARE(l[0].kind.seconds, 300.0);
        QCOMPARE(d.warnings, QStringList());
    }
    void propsAreShownAndDrawn()
    {
        Desk d(QStringLiteral("PropsPanel"), {340, 620}, some);
        QVERIFY(d.click(QStringLiteral("Two")));
        QCOMPARE(d.b.signs(), QStringList{QStringLiteral("Two")});
        auto *two = d.find(QStringLiteral("Two"));
        const QRectF r = two->mapRectToScene(QRectF(0, 0, two->width(), two->height()));
        // The ellipse is light in the middle of its black picture.
        const double k = d.window.effectiveDevicePixelRatio();
        QTRY_VERIFY(d.draw().pixelColor((r.topLeft() + QPointF(r.width() / 2, (r.width() - 4) * 9 / 32)).toPoint() * k).lightness() > 150);
        QVERIFY(d.click(QStringLiteral("Hide all props")));
        QVERIFY(d.b.signs().isEmpty());
    }
    void macrosRunAndAreFound()
    {
        for (const bool list : {false, true}) {
            Desk d(QStringLiteral("MacrosPanel"), {340, 620}, some);
            d.b.tools->setMacrosAsList(list);
            d.settle();
            QVERIFY(d.click(QStringLiteral("Run First")));
            QCOMPARE(d.b.signs(), QStringList{QStringLiteral("Two")});
            d.b.tools->setMacroSearch(QStringLiteral("sec"));
            d.settle();
            QVERIFY(!d.has(QStringLiteral("Run First")) && d.has(QStringLiteral("Run Second")));
            QCOMPARE(d.warnings, QStringList());
        }
    }
    void theWindowFollowsTheKeyboard()
    {
        Desk d(QStringLiteral("ToolsWindow"), {984, 632}, some);
        const auto l = d.b.ws().timers.items();
        QCOMPARE(d.b.tools->selected(), text(l[0].id));
        QVERIFY(d.click(QStringLiteral("Timer 2")));
        QCOMPARE(d.b.tools->selected(), text(l[1].id));
        d.b.tools->select(text(l[0].id));
        QVERIFY(d.click(QStringLiteral("Duplicate")));
        QCOMPARE(d.b.ws().timers.items().size(), 4);
        QCOMPARE(d.b.tools->selected(), text(d.b.ws().timers.items()[1].id));
        QVERIFY(d.click(QStringLiteral("Add timer")));
        QCOMPARE(d.b.ws().timers.items().size(), 5);
        QCOMPARE(d.warnings, QStringList());
    }
    void deletingAsksFirst()
    {
        Desk d(QStringLiteral("ToolsWindow"), {984, 632}, some);
        d.b.tools->setSectionName(QStringLiteral("macros"));
        d.settle();
        QVERIFY(d.click(QStringLiteral("Delete")));
        d.fade();
        QCOMPARE(d.b.ws().macros.items().size(), 2);
        d.key(Qt::Key_Escape);
        d.fade();
        QCOMPARE(d.b.ws().macros.items().size(), 2);
        QVERIFY(d.click(QStringLiteral("Delete")));
        d.fade();
        QVERIFY(d.click(QStringLiteral("Delete")));
        QCOMPARE(d.b.ws().macros.items().size(), 1);
        QCOMPARE(d.b.ws().macros.items()[0].name, QStringLiteral("Second"));
    }
    void problemsAreListed()
    {
        Desk d(QStringLiteral("ProblemBadge"), {300, 400}, some);
        QVERIFY(!d.has(QStringLiteral("1 problem")));
        d.b.run(Command::macro(QStringLiteral("nobody"), QStringLiteral("Gone")));
        d.settle();
        QVERIFY(d.has(QStringLiteral("1 problem")));
        QVERIFY(d.click(QStringLiteral("1 problem")));
        d.fade();
        QVERIFY(d.click(QStringLiteral("Dismiss")));
        QVERIFY(d.b.problems().isEmpty());
        QCOMPARE(d.warnings, QStringList());
    }

    // MARK: What the fields change

    void aTimerIsEdited()
    {
        Bench b;
        some(b);
        const auto id = b.ws().timers.items()[0].id;
        auto now = [&] { return *b.ws().timers.find(id); };
        TimerEdit e;
        e.setTimer(text(id));
        QCOMPARE(e.type(), QStringLiteral("countdown"));
        QCOMPARE(e.seconds(), 300.0);
        e.setName(QStringLiteral("Talk"));
        e.setSeconds(90);
        e.setOverruns(true);
        QCOMPARE(now().name, QStringLiteral("Talk"));
        QVERIFY(now().kind == Kind::countdown(90));
        QVERIFY(now().allowsOverrun);
        e.setType(QStringLiteral("elapsed"));
        QVERIFY(now().kind == Kind::elapsed(0));
        QVERIFY(!e.hasEnd());
        e.setSeconds(60);
        e.setTo(30); // An end lies behind the start.
        QCOMPARE(now().kind.to, std::optional(61.0));
        QVERIFY(e.hasEnd());
        // Without an identifier it is a draft.
        TimerEdit fresh;
        fresh.setName(QStringLiteral("New"));
        QCOMPARE(b.ws().timers.items().size(), 3);
        const auto made = fresh.add();
        QCOMPARE(b.ws().timers.items().size(), 4);
        QCOMPARE(text(b.ws().timers.items().last().id), made);
    }
    void aStyleOfItsOwn()
    {
        Bench b;
        const auto id = b.add(Kind::countdown(300));
        b.tools->settings->setStyle(std::nullopt, id);
        StyleEdit e;
        e.setTimer(text(id));
        QVERIFY(!e.own());
        e.setOwn(true);
        QVERIFY(e.own());
        const auto before = e.warnings().size();
        e.addWarning();
        QCOMPARE(e.warnings().size(), before + 1);
        e.setWarningTime(0, 42);
        e.setWarningColor(0, QColor(Qt::green));
        QCOMPARE(e.warnings()[0].toMap().value("seconds").toDouble(), 42.0);
        e.setFormat(2);
        QCOMPARE(int(b.tools->settings->style(id).format), 2);
        e.setOwn(false);
        QVERIFY(!e.own());
    }
    void objectsOfAProp()
    {
        Bench b;
        const auto id = b.prop(QStringLiteral("Text"));
        SlideEdit e;
        e.setProp(text(id));
        QCOMPARE(e.objects().size(), 1);
        QCOMPARE(e.index(), 0); // The only one is chosen from the beginning.
        e.select({});
        QCOMPARE(e.index(), -1);
        e.addShape(1);
        QCOMPARE(e.objects().size(), 2);
        QCOMPARE(e.facts().value("kind").toString(), QStringLiteral("shape"));
        e.moveObject(e.selected(), QRectF(10, 20, 300, 200));
        e.set(QStringLiteral("fillColor"), QColor(Qt::red));
        e.set(QStringLiteral("opacity"), 0.5);
        const auto shape = [&] { return ProSlide::parse(b.ws().props.find(id)->slide)->elements(); };
        QCOMPARE(shape()[1].frame(), ProRect(10, 20, 300, 200));
        QCOMPARE(shape()[1].opacity(), 0.5);
        QCOMPARE(shape()[1].fillColor()->color(), QColor(Qt::red));
        e.shift(-1);
        QCOMPARE(e.index(), 0);
        QCOMPARE(shape()[0].frame().width, 300.0);
        e.place(2, 2);
        QVERIFY(e.isAt(2, 2) && !e.isAt(0, 0));
        e.removeObject();
        QCOMPARE(shape().size(), 1);
        // The words follow a timer, and become words again.
        const auto t = b.add(Kind::countdown(300));
        e.select(shape()[0].id());
        e.set(QStringLiteral("source"), text(t));
        QCOMPARE(e.facts().value("source").toString(), text(t));
        e.set(QStringLiteral("source"), QStringLiteral("typed"));
        e.set(QStringLiteral("text"), QStringLiteral("Hello"));
        QCOMPARE(e.facts().value("source").toString(), QStringLiteral("typed"));
        QCOMPARE(e.facts().value("text").toString(), QStringLiteral("Hello"));
        e.setFit({{"size", 80}});
        QCOMPARE(e.facts().value("fit").toMap().value("size").toDouble(), 80.0);
        QCOMPARE(e.facts().value("fit").toMap().value("fills").toBool(), false);
    }
    void theLookAlwaysHasDigits()
    {
        Bench b;
        SlideEdit e;
        e.setProperty("isLook", true);
        QVERIFY(e.isStandard());
        QCOMPARE(e.facts().value("kind").toString(), QStringLiteral("digits"));
        e.set(QStringLiteral("bold"), false);
        e.setCovers(true);
        QVERIFY(!e.isStandard());
        const auto id = b.add(Kind::countdown(300));
        QVERIFY(b.run(Command::showTimer(id, true)));
        QCOMPARE(b.live().shownTimer()->slide.drawsBackground(), true);
        e.startOver();
        QVERIFY(e.isStandard());
    }
    void stepsOfAMacro()
    {
        Bench b;
        some(b);
        const auto id = b.ws().macros.items()[0].id;
        const auto steps = [&] { return b.ws().macros.find(id)->commands; };
        MacroEdit e;
        e.setMacro(id);
        QCOMPARE(e.stepRows()->count(), 2);
        const QString first = e.stepRows()->keyAt(0), second = e.stepRows()->keyAt(1);
        e.set(first, QStringLiteral("layer"), QStringLiteral("audio"));
        e.shift(second, -1);
        QCOMPARE(e.stepRows()->keyAt(0), second);
        QCOMPARE(steps()[0].kind, Command::Kind::Prop);
        e.move(second, {});
        QCOMPARE(steps()[1].kind, Command::Kind::Prop);
        e.copy(second);
        QCOMPARE(steps().size(), 3);
        e.remove(second);
        QCOMPARE(steps().size(), 2);
        // Every kind on offer makes a step that says what it does.
        for (const auto &g : e.choices()) for (const auto &k : g.toMap().value("kinds").toList()) {
            const auto m = k.toMap();
            QVERIFY2(LiveTools::hasSymbol(m.value("symbol").toString()), qPrintable(m.value("symbol").toString()));
            if (!m.value("enabled").toBool()) continue;
            const int n = steps().size();
            e.add(m.value("kind").toInt());
            QCOMPARE(steps().size(), n + 1);
            QVERIFY(!e.stepRows()->value(e.stepRows()->keyAt(n), QStringLiteral("summary")).toString().isEmpty());
        }
    }
    void aMacroThatLeadsBackSaysSo()
    {
        Bench b;
        const auto a = b.macro(QStringLiteral("A"), {});
        const auto c = b.macro(QStringLiteral("B"), {call(a)});
        MacroEdit e;
        e.setMacro(a.id);
        QVERIFY(!e.leadsBack());
        b.ws().macros.editItem(a.id, [&](MacroSpec &m) { m.commands = {call(c)}; });
        QVERIFY(e.leadsBack());
    }
};
AMVON_TEST(PageTests)
#include "PageTests.moc"
