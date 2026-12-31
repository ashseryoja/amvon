#include "Desk.h"
#include "LiveTools/Edits.h"
#include "LiveTools/Module.h"

using namespace amvon;

/// Whatever is changed or deleted here comes back with Ctrl+Z, one step for one thing that was done.
class UndoTests : public QObject {
    Q_OBJECT
    template<class T> static QStringList names(const Store<T> &s) { QStringList r; for (const auto &x : s.items()) r.append(x.name); return r; }
    static QString front(const Bench &b) { return b.context->ui()->notices()->current().value(QStringLiteral("text")).toString(); }
private slots:
    void whatIsDeletedComesBackWhole()
    {
        Bench b;
        auto &t = *b.tools;
        const auto timer = b.add(Kind::countdown(5));
        b.add(Kind::countdown(6));
        TimerStyle s;
        s.format = TimerFormat::Seconds;
        t.settings->setStyle(s, timer);
        const auto m = b.macro(QStringLiteral("Lights"), {});
        MacroEdit e;
        e.setMacro(m.id);
        e.setShortcut(QVariantMap{{"keyCode", 18}, {"modifiers", 4096}});
        const auto keys = [&] { return t.settings->shortcut(m.id); };
        QVERIFY(keys());
        const auto p = b.prop(QStringLiteral("Logo"));

        t.remove(QStringLiteral("timers"), text(timer));
        QCOMPARE(names(b.ws().timers), QStringList{QStringLiteral("Timer 2")});
        QVERIFY(!t.settings->hasStyle(timer));
        QCOMPARE(front(b), QStringLiteral("Deleted “Timer 1”."));
        QCOMPARE(t.undo().undoName(), QStringLiteral("Delete timer"));
        t.undo().undo();
        QCOMPARE(names(b.ws().timers), (QStringList{QStringLiteral("Timer 1"), QStringLiteral("Timer 2")}));
        QCOMPARE(t.settings->style(timer).format, TimerFormat::Seconds);
        QCOMPARE(front(b), QString());

        t.remove(QStringLiteral("macros"), m.id);
        QVERIFY(b.ws().macros.items().isEmpty() && !keys());
        t.undo().undo();
        QCOMPARE(names(b.ws().macros), QStringList{QStringLiteral("Lights")});
        QVERIFY(keys());

        t.remove(QStringLiteral("props"), text(p));
        QVERIFY(b.ws().props.items().isEmpty());
        t.undo().undo();
        QCOMPARE(names(b.ws().props), QStringList{QStringLiteral("Logo")});
        t.undo().redo();
        QVERIFY(b.ws().props.items().isEmpty());
        // Something that is gone already changes nothing.
        const QString last = t.undo().undoName();
        t.remove(QStringLiteral("props"), text(p));
        QCOMPARE(t.undo().undoName(), last);
    }
    void copiesAndNewOnes()
    {
        Bench b;
        auto &t = *b.tools;
        const auto timer = t.addTimer();
        TimerStyle s;
        s.format = TimerFormat::Seconds;
        t.settings->setStyle(s, timer);
        t.duplicate(QStringLiteral("timers"), text(timer));
        QCOMPARE(names(b.ws().timers), (QStringList{QStringLiteral("Timer"), QStringLiteral("Timer copy")}));
        const auto copy = b.ws().timers.items()[1].id;
        QVERIFY(t.settings->hasStyle(copy));
        QCOMPARE(t.selected(), text(copy));
        t.undo().undo(); // the copy and its look are one step
        QCOMPARE(names(b.ws().timers), QStringList{QStringLiteral("Timer")});
        QVERIFY(!t.settings->hasStyle(copy) && t.settings->hasStyle(timer));
        QCOMPARE(t.selected(), text(timer));
        t.undo().undo();
        QVERIFY(b.ws().timers.items().isEmpty());
        t.undo().redo();
        QCOMPARE(b.ws().timers.items().value(0).id, timer);
        // A song looks for exactly this name.
        t.createMissing(QStringLiteral("abc"), QStringLiteral("Lights"));
        t.createMissing(QStringLiteral("def"), QStringLiteral("Lights"));
        QCOMPARE(names(b.ws().macros), (QStringList{QStringLiteral("Lights"), QStringLiteral("Lights")}));
        t.undo().undo();
        QCOMPARE(b.ws().macros.items().size(), 1);
    }
    void typingIsOneStepAndEverythingElseAnother()
    {
        Bench b;
        const auto id = b.add(Kind::countdown(300));
        const auto now = [&] { return *b.ws().timers.find(id); };
        TimerEdit e;
        e.setTimer(text(id));
        for (const char *n : {"T", "Ta", "Talk"}) e.setName(QString::fromLatin1(n));
        e.setSeconds(60);
        e.setSeconds(90);
        e.setOverruns(true);
        auto &u = b.tools->undo();
        u.undo();
        QVERIFY(!now().allowsOverrun && now().kind == Kind::countdown(90));
        u.undo();
        QVERIFY(now().kind == Kind::countdown(300));
        QCOMPARE(now().name, QStringLiteral("Talk"));
        u.undo();
        QCOMPARE(now().name, QStringLiteral("Timer 1"));
        QVERIFY(!u.canUndo());
        // Its own look
        StyleEdit s;
        s.setTimer(text(id));
        b.tools->settings->setStyle(std::nullopt, id);
        s.setOwn(true);
        const auto all = s.warnings();
        s.addWarning();
        s.setWarningTime(0, 40);
        s.setWarningTime(0, 41);
        s.removeWarning(0);
        u.undo();
        QCOMPARE(s.warnings()[0].toMap().value("seconds").toDouble(), 41.0);
        u.undo();
        u.undo();
        QCOMPARE(s.warnings(), all);
        u.undo();
        QVERIFY(!s.own());
        QVERIFY(!u.canUndo());
    }
    void objectsOfAProp()
    {
        Bench b;
        const auto id = b.prop(QStringLiteral("Words"));
        SlideEdit e;
        e.setProp(text(id));
        auto &u = b.tools->undo();
        const auto all = [&] { return ProSlide::parse(b.ws().props.find(id)->slide)->elements(); };
        const QByteArray before = b.ws().props.find(id)->slide;
        e.addShape(1);
        const QString shape = e.selected();
        for (int x = 1; x <= 5; ++x) e.moveObject(shape, QRectF(10 * x, 20, 300, 200));
        e.removeObject();
        QCOMPARE(all().size(), 1);
        u.undo();
        QCOMPARE(all().size(), 2);
        QCOMPARE(all()[1].frame(), ProRect(50, 20, 300, 200));
        u.undo(); // the whole way it was dragged
        QVERIFY(!(all()[1].frame() == ProRect(50, 20, 300, 200)));
        u.undo();
        QCOMPARE(b.ws().props.find(id)->slide, before);
        QVERIFY(!u.canUndo());
    }
    void startingTheLookOver()
    {
        Bench b;
        SlideEdit e;
        e.setProperty("isLook", true);
        auto &u = b.tools->undo();
        e.setCovers(true);
        e.setTransition(transitions::map(Transition{Transition::Kind::Cut, 0}));
        const auto mine = b.tools->settings->config().timerLook;
        e.startOver();
        QVERIFY(e.isStandard());
        QCOMPARE(u.undoName(), QStringLiteral("Start the timer look over"));
        u.undo();
        QVERIFY(b.tools->settings->config().timerLook == mine && e.covers());
        u.undo();
        u.undo();
        QVERIFY(e.isStandard());
    }
    void stepsOfAMacro()
    {
        Bench b;
        const auto one = b.prop(QStringLiteral("One"));
        const auto m = b.macro(QStringLiteral("M"), {Command::clear(OutputLayer::Props), Command::prop(one, true)});
        const auto steps = [&] { return b.ws().macros.find(m.id)->commands; };
        MacroEdit e;
        e.setMacro(m.id);
        auto &u = b.tools->undo();
        e.remove(e.stepRows()->keyAt(0));
        QCOMPARE(steps().size(), 1);
        u.undo();
        QCOMPARE(steps(), m.commands);
        QCOMPARE(e.stepRows()->count(), 2);
        e.move(e.stepRows()->keyAt(1), e.stepRows()->keyAt(0));
        e.copy(e.stepRows()->keyAt(0));
        QCOMPARE(steps().size(), 3);
        u.undo();
        QCOMPARE(steps().size(), 2);
        u.undo();
        QCOMPARE(steps(), m.commands);
        QVERIFY(!u.canUndo());
    }
    void collectionsAreOneStep()
    {
        Bench b;
        auto &t = *b.tools;
        t.setSectionName(QStringLiteral("macros"));
        QStringList ids;
        for (const char *n : {"A", "B", "C"}) {
            const auto m = b.macro(QString::fromLatin1(n), {});
            ids.append(m.id);
            b.ws().macros.editItem(m.id, [&](MacroSpec &x) { x.collection = QString::fromLatin1(n).toLower(); });
        }
        const auto homes = [&] { QStringList r; for (const auto &m : b.ws().macros.items()) r.append(m.name + m.collection); return r; };
        const QStringList before = homes(), order{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
        QCOMPARE(t.macroCollections(), order);
        // Into another one, right behind the entry that is there.
        t.place(ids[0], QStringLiteral("b"), {});
        QCOMPARE(homes(), (QStringList{QStringLiteral("Bb"), QStringLiteral("Cc"), QStringLiteral("Ab")}));
        t.undo().undo();
        QCOMPARE(homes(), before);
        QCOMPARE(t.neighbour(QStringLiteral("a")), QStringLiteral("b"));
        QCOMPARE(t.neighbour(QStringLiteral("c")), QStringLiteral("b"));
        t.removeCollection(QStringLiteral("c"));
        QCOMPARE(homes(), (QStringList{QStringLiteral("Aa"), QStringLiteral("Bb"), QStringLiteral("Cb")}));
        QCOMPARE(t.macroCollections(), (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
        QCOMPARE(front(b), QStringLiteral("Removed the collection “c”."));
        t.undo().undo();
        QCOMPARE(homes(), before);
        QCOMPARE(t.macroCollections(), order);
        t.renameCollection(QStringLiteral("a"), QStringLiteral("b"));
        QCOMPARE(t.macroCollections(), (QStringList{QStringLiteral("b"), QStringLiteral("c")}));
        t.undo().undo();
        QCOMPARE(homes(), before);
        QCOMPARE(t.macroCollections(), order);
        // The last one stays.
        t.removeCollection(QStringLiteral("a"));
        t.removeCollection(QStringLiteral("b"));
        QCOMPARE(t.neighbour(QStringLiteral("c")), QString());
        t.removeCollection(QStringLiteral("c"));
        QCOMPARE(t.macroCollections(), QStringList{QStringLiteral("c")});
    }
    void theWindowTakesItBack()
    {
        Desk d(QStringLiteral("ToolsWindow"), {984, 632}, [](Bench &b) {
            for (const char *n : {"One", "Two"}) {
                const auto m = b.macro(QString::fromLatin1(n), {});
                b.ws().macros.editItem(m.id, [&](MacroSpec &x) { x.collection = QString::fromLatin1(n) + QStringLiteral("s"); });
            }
            b.tools->setSectionName(QStringLiteral("macros"));
        });
        QVERIFY(d.click(QStringLiteral("Collection Twos")));
        d.fade();
        QVERIFY(d.has(QStringLiteral("Remove, and move its items to “Ones”")));
        const auto shots = qEnvironmentVariable("AMVON_SHOTS");
        if (!shots.isEmpty()) d.draw().save(shots + QStringLiteral("/live-collection.png"));
        QVERIFY(d.click(QStringLiteral("Remove, and move its items to “Ones”")));
        d.fade();
        QVERIFY(!d.has(QStringLiteral("Collection Twos")));
        QCOMPARE(d.b.ws().macros.items().size(), 2);
        QVERIFY(d.click(QStringLiteral("Delete")));
        d.fade();
        if (!shots.isEmpty()) d.draw().save(shots + QStringLiteral("/live-delete.png"));
        QVERIFY(d.click(QStringLiteral("Delete")));
        QCOMPARE(names(d.b.ws().macros), QStringList{QStringLiteral("Two")});
        d.b.tools->undo().undo();
        d.b.tools->undo().undo();
        QVERIFY(d.b.tools->macroCollections().contains(QStringLiteral("Twos")));
        QCOMPARE(d.warnings, QStringList());
    }
    void menusOfferWhatIsPossible()
    {
        QTemporaryDir folder;
        Workspace w(folder.path());
        AppContext c(&w);
        auto module = makeLiveTools();
        module->activate(&c);
        const auto can = [&](const char *title) {
            for (const auto &m : c.ui()->menus()) for (const auto &i : m.toMap().value(QStringLiteral("items")).toList()) if (i.toMap().value(QStringLiteral("title")).toString() == QString::fromUtf8(title)) return i.toMap().value(QStringLiteral("enabled")).toBool();
            qWarning("no %s", title);
            return false;
        };
        const auto state = [&] { return QList<bool>{can("Start all timers"), can("Stop all timers"), can("Reset all timers"), can("Hide the timer on the screen")}; };
        QCOMPARE(state(), (QList<bool>{false, false, false, false}));
        const auto id = LiveTools::instance()->addTimer();
        QCOMPARE(state(), (QList<bool>{true, false, false, false}));
        LiveTools::instance()->startAll();
        LiveTools::instance()->showTimer(text(id), true);
        QCOMPARE(state(), (QList<bool>{false, true, true, true}));
        LiveTools::instance()->stopAll();
        QCOMPARE(state(), (QList<bool>{true, false, true, true}));
        module->finish();
    }
};
AMVON_TEST(UndoTests)
#include "UndoTests.moc"
