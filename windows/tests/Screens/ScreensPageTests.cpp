#include "Render/SlideParts.h"
#include "Room.h"
#include "Render/LiveValues.h"
#include "Screens/Module.h"
#include "Screens/Setup/Setup.h"

using namespace amvon;
using namespace amvon::tests;
using Kind = OutputTarget::Kind::Type;
using Arranged = ScreenSpec::Arrangement::Type;

/// The page “Screens”: every button and field, by what it changes in the workspace.
class ScreensPageTests : public QObject {
    Q_OBJECT
private slots:
    void addsScreensForEverythingTheyCanBeShownOn()
    {
        Room r;
        const auto before = r.ws.screens.items().size();
        QVERIFY(r.pick("newScreen", "Projector, " + projector().summary(), "audience"));
        QCOMPARE(r.ws.screens.items().size(), before + 1);
        const auto &wall = r.ws.screens.items().last();
        QVERIFY(!wall.isStage);
        QCOMPARE(wall.outputs[0].displayUUID, "B");
        QCOMPARE(wall.size, (ProSize{1920, 1080}));
        QCOMPARE(r.model.screens()->screen()["id"].toString(), text(wall.id)); // the new one is chosen
        QVERIFY(r.pick("newScreen", "NDI signal/" + SignalFormat::all().first().title, "stage"));
        QVERIFY(r.pick("newScreen", "NDI signal/" + SignalFormat::usual().title, "audience"));
        const auto l = r.ws.screens.items().mid(before + 1);
        QCOMPARE(l[0].outputs[0].kind.name, "Amvon");
        QCOMPARE(l[1].outputs[0].kind.name, "Amvon 2"); // signals are told apart by their names alone
        QVERIFY(l[0].isStage && !l[1].isStage && l[0].name != l[1].name);
        QVERIFY(r.pick("newScreen", "Window/1280 × 720", "audience"));
        QCOMPARE(r.ws.screens.items().last().size, (ProSize{1280, 720}));
        QVERIFY(r.pick("newScreen", "Grid", "audience"));
        QCOMPARE(r.ws.screens.items().last().size, (ProSize{3840, 1080}));
        QVERIFY(r.pick("newScreen", "Edge blend", "audience"));
        QCOMPARE(r.model.screens()->screen()["arrangement"].toString(), "blend");
        QCOMPARE(r.model.screens()->outputs()->count(), 2);
        QVERIFY(r.pick("newScreen", "Mirrored", "stage"));
        QCOMPARE(column(r.model.screens()->stage(), "name").last(), "Stage 2");
    }
    void namesAreKept()
    {
        Room r;
        r.model.screens()->put("name", "  Balcony ");
        QCOMPARE(r.screen(0).name, "Balcony");
        r.model.screens()->put("name", "  ");
        QCOMPARE(r.screen(0).name, "Balcony");
        QCOMPARE(column(r.model.screens()->audience(), "name"), QStringList("Balcony"));
    }
    void movesAmongItsOwnKind()
    {
        Room r;
        r.model.addScreen(false);
        r.model.addScreen(true);
        auto *p = r.model.screens();
        const auto names = column(p->audience(), "name");
        QCOMPARE(names.size(), 2);
        const auto first = p->audience()->at(0)["id"].toString();
        QVERIFY(!r.pick("screen", "Move up", first));
        QVERIFY(r.pick("screen", "Move down", first));
        QCOMPARE(column(p->audience(), "name"), QStringList({names[1], names[0]}));
        QVERIFY(!r.pick("screen", "Move down", first));
    }
    void aCopyHasNoOutputAndTheSameLook()
    {
        Room r;
        const auto ref = theme(r.ws);
        const auto first = r.screen(0).id;
        r.ws.screens.edit([](auto &l) { assign(l[0].outputs[0], projector()); });
        r.ws.looks.edit([&](auto &l) { LookSpec::Screen x; x.theme = ref; l[0].screens.insert(first, x); });
        const QString name = r.screen(0).name;
        r.model.screens()->duplicate(text(first));
        const auto copy = r.screen(1);
        QCOMPARE(copy.name, name + " copy");
        QCOMPARE(copy.outputs[0].kind.type, Kind::None);
        QCOMPARE(r.ws.looks.items()[0].screen(copy.id).theme, ref);
        QCOMPARE(r.model.screens()->screen()["id"].toString(), text(copy.id));
        r.model.remove("screen", text(copy.id));
        QVERIFY(!r.ws.screens.find(copy.id));
        for (const auto &l : r.ws.looks.items()) QVERIFY(!l.screens.contains(copy.id));
    }
    void whatNobodySeesGoesAtOnceAndComesBack()
    {
        Room r;
        const auto ref = theme(r.ws);
        const auto old = r.screen(0);
        r.ws.looks.edit([&](auto &l) { LookSpec::Screen x; x.theme = ref; l[0].screens.insert(old.id, x); });
        QSignalSpy asked(&r.model, &setup::ScreensModel::asking);
        QVERIFY(r.pick("screen", "Delete", text(old.id)));
        QCOMPARE(asked.size(), 0);
        QVERIFY(!r.ws.screens.find(old.id));
        auto *notices = r.context.ui()->notices();
        QCOMPARE(notices->current()["text"].toString(), "Deleted “" + old.name + "”.");
        notices->act();
        QCOMPARE(r.screen(0), old);
        QCOMPARE(r.ws.looks.items()[0].screen(old.id).theme, ref); // and what the Looks say about it
        QVERIFY(notices->current().isEmpty());
        QVERIFY(r.model.undo()->redo());
        QVERIFY(!r.ws.screens.find(old.id));
        QVERIFY(!r.context.undo()->canUndo()); // the main window knows nothing of it
    }
    void whatIsOnAirIsAskedAbout()
    {
        Room r;
        const auto id = r.screen(0).id;
        r.ws.screens.edit([](auto &l) { assign(l[0].outputs[0], projector()); });
        r.context.live()->setAudienceEnabled(true);
        r.outputs.apply();
        QSignalSpy asked(&r.model, &setup::ScreensModel::asking);
        r.model.remove("screen", text(id));
        QCOMPARE(asked.size(), 1);
        QVERIFY(r.ws.screens.find(id));
        r.model.confirm();
        QVERIFY(!r.ws.screens.find(id));
        r.model.confirm(); // once
        QVERIFY(r.model.undo()->undo());
        QVERIFY(r.ws.screens.find(id));
        QVERIFY(!r.model.undo()->canUndo());
    }
    void whatIsTypedOrDraggedIsOneStepBack()
    {
        Room r;
        auto *p = r.model.screens();
        const auto old = r.screen(0);
        p->put("cornersEnabled", true);
        for (const double x : {0.05, 0.1, 0.15}) p->moveCorner(0, x, x);
        p->put("red", 0.2); p->put("red", 0.3);
        auto *u = r.model.undo();
        QVERIFY(u->undo()); QCOMPARE(r.screen(0).outputs[0].red, 0.0);
        QVERIFY(u->undo()); QCOMPARE(r.screen(0).outputs[0].corners, OutputTarget().corners);
        QVERIFY(u->undo()); QCOMPARE(r.screen(0), old);
        QVERIFY(!u->canUndo());
    }
    void theLastScreenCanGoToo()
    {
        Room r;
        while (!r.ws.screens.items().isEmpty()) r.model.remove("screen", text(r.screen(0).id));
        QVERIFY(r.model.screens()->screen().isEmpty());
        r.model.screens()->put("name", "x"); // nothing to change, nothing breaks
        r.model.screens()->moveCorner(0, 0.1, 0.1);
        QVERIFY(r.titles("output").isEmpty());
    }
    void arrangesOutputs()
    {
        Room r;
        auto *p = r.model.screens();
        QVERIFY(r.pick("arrangement", "Grid"));
        QCOMPARE(r.screen(0).arrangement.type, Arranged::Grid);
        p->put("columns", 3);
        p->put("rows", 2);
        QCOMPARE(p->outputs()->count(), 6);
        QCOMPARE(r.screen(0).size, (ProSize{5760, 2160}));
        const auto places = setup::ScreensPage::frames(r.screen(0), QSizeF(600, 200));
        QCOMPARE(places.size(), 6);
        for (const auto &f : places) QVERIFY(QRectF(0, 0, 600, 200).contains(f) && f.width() > 40);
        for (qsizetype i = 0; i < places.size(); ++i) for (qsizetype j = i + 1; j < places.size(); ++j) QVERIFY(!places[i].intersects(places[j]));
        p->chooseOutput(5);
        QCOMPARE(p->output(), 5);
        QVERIFY(r.pick("arrangement", "Mirrored"));
        QVERIFY(p->output() < p->outputs()->count());
        p->put("count", 3);
        QCOMPARE(p->outputs()->count(), 3);
    }
    void sendsAnOutputSomewhereElse()
    {
        Room r;
        auto *p = r.model.screens();
        QVERIFY(r.pick("output", "2. Projector, " + projector().summary()));
        QCOMPARE(p->target()["kind"].toString(), "display");
        QCOMPARE(r.ticked("output"), "2. Projector, " + projector().summary());
        r.displays.plug({builtIn()});
        QCOMPARE(r.ticked("output"), "Projector"); // still set up, not connected
        QVERIFY(!p->problems().isEmpty());
        QVERIFY(r.pick("output", "NDI signal/" + SignalFormat::usual().title));
        QCOMPARE(p->target()["kind"].toString(), "ndi");
        p->put("signalName", "Hall");
        p->put("groups", "video, church");
        p->put("sendsSound", true);
        QVERIFY(r.pick("rate", "59.94"));
        p->put("alpha", "straight");
        const auto t = r.screen(0).outputs[0];
        QCOMPARE(t.kind.name, "Hall");
        QCOMPARE(t.ndi->groups, "video, church");
        QVERIFY(t.ndi->sendsSound);
        QCOMPARE(t.ndi->rateN, 60000);
        QCOMPARE(t.ndi->alpha, NDISignal::Alpha::Straight);
        QVERIFY(r.pick("output", "No output"));
        QCOMPARE(p->target()["kind"].toString(), "none");
    }
    void ownFormatStaysOpenUntilAUsualOneIsChosen()
    {
        Room r;
        QVERIFY(r.pick("output", "NDI signal/" + SignalFormat::usual().title));
        QVERIFY(!r.model.screens()->target()["isOwnFormat"].toBool());
        QVERIFY(r.pick("format", "Own size"));
        QVERIFY(r.model.screens()->target()["isOwnFormat"].toBool());
        QCOMPARE(r.ticked("format"), "Own size");
        r.model.screens()->put("width", 1000);
        QCOMPARE(r.screen(0).size.width, 1000.0);
        QVERIFY(r.pick("format", SignalFormat::usual().title));
        QVERIFY(!r.model.screens()->target()["isOwnFormat"].toBool());
        QCOMPARE(r.screen(0).size, (ProSize{1920, 1080}));
    }
    void fillsPartsOfADisplay()
    {
        Room r;
        auto *p = r.model.screens();
        QVERIFY(r.pick("output", "2. Projector, " + projector().summary()));
        QVERIFY(r.pick("part", title(DisplayPart::Halves)));
        QCOMPARE(p->target()["partColumns"].toInt(), 2);
        QCOMPARE(r.screen(0).size, (ProSize{960, 1080}));
        p->put("partCell", 1);
        QCOMPARE(r.screen(0).outputs[0].frame, (ProRect{0.5, 0, 0.5, 1}));
        QVERIFY(r.pick("part", title(DisplayPart::Own)));
        QVERIFY(p->target()["isOwnPart"].toBool());
        p->put("partWidth", 25);
        QVERIFY(near(r.screen(0).outputs[0].frame.width, 0.25, 1e-9));
    }
    void coloursAndCornersGoBack()
    {
        Room r;
        auto *p = r.model.screens();
        p->put("red", 0.5);
        p->put("black", -3);
        p->put("delay", 7);
        QCOMPARE(r.screen(0).outputs[0].red, 0.5);
        QCOMPARE(r.screen(0).outputs[0].black, 0.0);
        QCOMPARE(r.screen(0).outputs[0].delayFrames, 7);
        QVERIFY(!p->target()["isPlain"].toBool());
        p->resetColours();
        QVERIFY(p->target()["isPlain"].toBool());
        p->put("cornersEnabled", true);
        p->moveCorner(0, 0.9, 0.9); // stays in its own quarter
        auto c = p->target()["corners"].toList()[0].toMap();
        QVERIFY(c["x"].toDouble() < 0.5 && c["y"].toDouble() < 0.5);
        p->put("across1", 192);
        c = p->target()["corners"].toList()[1].toMap();
        QVERIFY(near(c["x"].toDouble(), 0.9, 1e-6) && near(c["across"].toDouble(), 192, 1e-6));
        p->resetCorners();
        QVERIFY(p->target()["isStraight"].toBool());
    }
    void testPicturesBelongToAScreen()
    {
        Room r;
        const auto id = r.screen(0).id;
        QCOMPARE(r.ticked("pattern"), "Off");
        QVERIFY(r.pick("pattern", title(allPatterns[0])));
        QVERIFY(r.outputs.pattern(id));
        QCOMPARE(r.model.screens()->screen()["pattern"].toString(), title(allPatterns[0]));
        r.model.remove("screen", text(id));
        QVERIFY(!r.outputs.pattern(id));
    }
    void stageScreensLeadToTheirLayout()
    {
        Room r;
        r.model.screens()->choose(text(r.place.screen(true)));
        QVERIFY(r.pick("stageLayout", "Speaker"));
        QCOMPARE(StageValues::layout(r.place.screen(true), r.ws).name, "Speaker");
        r.model.screens()->editLayout();
        QCOMPARE(r.model.section(), "stage");
        QCOMPARE(r.model.stage()->layout()["name"].toString(), "Speaker");
    }
    void onlyChangedRowsAreTold()
    {
        Room r;
        r.model.addScreen(false);
        r.model.screens()->choose(text(r.screen(0).id));
        auto *rows = r.model.screens()->audience();
        QSignalSpy data(rows, &QAbstractItemModel::dataChanged), reset(rows, &QAbstractItemModel::modelReset), gone(rows, &QAbstractItemModel::rowsRemoved);
        r.model.screens()->put("name", "Other");
        QCOMPARE(data.size(), 1);
        QCOMPARE(data[0][0].toModelIndex().row(), 0);
        QCOMPARE(data[0][1].toModelIndex().row(), 0);
        QVERIFY(reset.isEmpty() && gone.isEmpty());
    }
    void startingLayoutsAreOfferedOnce()
    {
        QTemporaryDir folder;
        const auto open = [&](bool clear) {
            Workspace ws(folder.path());
            AppContext c(&ws);
            Store<ScreensPreferences> p(ws.settingsPath("screens-preferences"), {ScreensPreferences()});
            OutputController o(&c, nullptr);
            LookController l(&c, &p);
            setup::ScreensModel m(&c, &o, &l, &p);
            const auto n = ws.stageLayouts.items().size();
            if (clear) ws.stageLayouts.set({});
            p.save();
            ws.stageLayouts.save();
            return n;
        };
        QCOMPARE(open(true), 3);
        QCOMPARE(open(false), 0);
    }
    void menusLeadToThePagesAndHaveTheirOwnShortcuts()
    {
        Place place;
        OutputController o(&place.context, nullptr);
        Store<ScreensPreferences> p(place.ws.settingsPath("screens-preferences"), {ScreensPreferences()});
        LookController looks(&place.context, &p);
        addSetupPages(&place.context);
        auto *ui = place.context.ui();
        QCOMPARE(ui->entries("window").size(), 1);
        QCOMPARE(ui->entries("window")[0].toMap()["id"].toString(), "screens");
        QCOMPARE(ui->entries("settings").size(), 1);
        QCOMPARE(ui->entries("toolbar").size(), 1);
        const auto run = [&](const QString &title) { for (const auto &i : ui->menuItems()) if (i.title == title) { const auto a = i.action; a(); return true; } return false; };
        QSignalSpy window(ui, &UIRegistry::windowRequested);
        for (const auto *t : {"Configure screens…", "Edit Looks…", "Edit stage layouts…", "Edit masks…"}) QVERIFY(run(QString::fromUtf8(t)));
        QCOMPARE(window.size(), 4);
        const auto id = looks.create();
        looks.rename(id, "Talk");
        place.ws.looks.flush();
        QCoreApplication::processEvents();
        QVERIFY(run("Use Look “Talk”")); // the menu follows the list
        QCOMPARE(place.live.look(), id);
        QList<std::pair<int, quint32>> used;
        for (const auto &i : ui->menuItems()) if (i.key.isValid()) { const std::pair<int, quint32> k(i.key.keyCode, i.key.modifiers); QVERIFY2(!used.contains(k), qPrintable(i.title)); used.append(k); }
        QVERIFY(used.size() >= 4);
    }
    void settingsAreKept()
    {
        Room r;
        r.model.setTurnsOnStage(true);
        r.model.setControlsSlides(false);
        QVERIFY(r.preferences.items()[0].turnsOnStage && !r.preferences.items()[0].controlsSlidesFromOutputs && !r.preferences.items()[0].turnsOnAudience);
    }
    void settingsTellHowLongDrawingTakes()
    {
        Room r;
        RenderStatistics::reset();
        QCOMPARE(r.model.speed().value(QStringLiteral("draw")).toString(), QStringLiteral("Nothing drawn yet"));
        RenderStatistics::drew(0.0234); RenderStatistics::blocked(0.002);
        QCOMPARE(r.model.speed().value(QStringLiteral("draw")).toString(), QStringLiteral("23.4 ms, in the background"));
        QCOMPARE(r.model.speed().value(QStringLiteral("main")).toString(), QStringLiteral("2.0 ms of a 16.7 ms frame"));
        QVERIFY(!r.model.speed().value(QStringLiteral("isLate")).toBool());
        RenderStatistics::blocked(0.03);
        QVERIFY(r.model.speed().value(QStringLiteral("isLate")).toBool());
        RenderStatistics::reset();
    }
};
AMVON_TEST(ScreensPageTests)
#include "ScreensPageTests.moc"
