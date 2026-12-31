#include "Core/EditedList.h"
#include "Core/Feature.h"
#include "Core/MediaFiles.h"
#include <QFile>
#include <QTemporaryDir>
#include "Tests.h"

using namespace amvon;

/// What every module stands on: careful reading, undo of lists, messages, files that are added.
class BaseTests : public QObject {
    Q_OBJECT
    static TimerSpec timer(const QString &name) { TimerSpec t; t.name = name; return t; }
    static QStringList names(const Store<TimerSpec> &s) { QStringList l; for (const auto &t : s.items()) l << t.name; return l; }
    static QStringList setAside(const QString &folder) { return QDir(folder).entryList({QStringLiteral("*.unreadable-*")}); }
private slots:
    void oneBadEntryDoesNotTakeTheOthers()
    {
        QTemporaryDir dir;
        { Workspace w(dir.path()); w.timers.set({timer("One"), timer("Two"), timer("Three")}); w.flush(); }
        const QString file = dir.filePath("Settings/timers.json");
        auto a = QJsonDocument::fromJson(*files::read(file)).array();
        a[1] = QStringLiteral("nonsense");
        auto o = a[2].toObject(); o["name"] = 5; o["somethingNew"] = true; a[2] = o; // a field of another version
        const auto damaged = QJsonDocument(a).toJson();
        QVERIFY(files::write(file, damaged));
        Workspace w(dir.path());
        QStringList told; QString kept;
        w.onTrouble([&](const QString &t, const QString &f) { told << t; kept = f; });
        QCOMPARE(w.timers.items().size(), 2);
        QCOMPARE(w.timers.items()[0].name, "One");
        QCOMPARE(w.timers.items()[1].id, QUuid(o["id"].toString()));
        QCOMPARE(told.size(), 1);
        QVERIFY(told[0].startsWith("2 entries of “Timers”"));
        QCOMPARE(files::read(kept), damaged);
    }
    void whatIsNoListIsKeptBesideTheNewOne()
    {
        QTemporaryDir dir;
        QVERIFY(files::write(dir.filePath("Settings/macros.json"), "{ half"));
        Workspace w(dir.path());
        QStringList told;
        w.onTrouble([&](const QString &t, const QString &) { told << t; });
        QCOMPARE(told.size(), 1);
        MacroSpec m; m.name = "Start"; w.macros.set({m}); w.flush();
        QCOMPARE(setAside(dir.filePath("Settings")).size(), 1);
        QCOMPARE(files::read(dir.filePath("Settings/") + setAside(dir.filePath("Settings"))[0]), QByteArray("{ half"));
        QCOMPARE(Workspace(dir.path()).macros.items().size(), 1);
    }
    void aFileThatCannotBeReadIsNotOverwritten()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("Settings/timers.json");
        QVERIFY(files::write(file, "[]"));
        QVERIFY(QFile::setPermissions(file, QFileDevice::WriteOwner));
        if (files::read(file)) QSKIP("Everything can be read here");
        {
            Workspace w(dir.path());
            QStringList told; w.onTrouble([&](const QString &t, const QString &) { told << t; });
            QCOMPARE(told.size(), 1);
            w.timers.set({timer("New")}); w.flush();
            QCOMPARE(told.size(), 1);
        }
        QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QCOMPARE(files::read(file), QByteArray("[]"));
    }
    void aFailedSaveIsToldOnce()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        QStringList told; w.onTrouble([&](const QString &t, const QString &) { told << t; });
        const QString file = dir.filePath("Settings/timers.json");
        QFile::remove(file); QVERIFY(QDir().mkpath(file + "/in the way"));
        w.timers.set({timer("A")}); w.flush();
        w.timers.set({timer("B")}); w.flush();
        QCOMPARE(told.size(), 1);
        QVERIFY(QDir(file).removeRecursively());
        w.timers.set({timer("C")}); w.flush();
        QCOMPARE(names(Workspace(dir.path()).timers), QStringList{"C"});
    }
    void theWorkspaceKnowsEveryListOfTheModules()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        const auto before = w.lists().size();
        {
            Store<TimerSpec> own(w, "somebody"); QCOMPARE(w.list("somebody"), &own); QCOMPARE(w.lists().size(), before + 1);
            own.set({timer("X")}); w.flush();
            QSignalSpy replaced(&own, &StoreBase::replaced);
            QVERIFY(own.replace(json::write(QList<TimerSpec>{timer("Y")}).isArray() ? QJsonDocument(json::write(QList<TimerSpec>{timer("Y")}).toArray()).toJson() : QByteArray()));
            QCOMPARE(names(own), QStringList{"Y"}); QCOMPARE(replaced.size(), 1); QVERIFY(!own.replace("no list"));
        }
        QCOMPARE(w.lists().size(), before);
    }

    // MARK: Undo
    /// A setting that is dragged: one step, back to where it began and again to where it ended.
    void draggedValueIsOneStep()
    {
        UndoHub u;
        double v = 1;
        const auto set = [&](double to) { u.change<double>("Size", "size", v, to, [&](const double &x) { v = x; }); };
        for (const double x : {2.0, 3.0, 4.0}) set(x);
        QVERIFY(u.undo() && !u.canUndo());
        QCOMPARE(v, 1.0);
        QVERIFY(u.redo() && !u.canRedo());
        QCOMPARE(v, 4.0);
        // What follows is another step.
        set(5);
        QVERIFY(u.undo());
        QCOMPARE(v, 4.0);
        QVERIFY(u.undo());
        QCOMPARE(v, 1.0);
    }
    void undoTakesBackOnlyItsOwnChange()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        UndoHub u;
        const auto a = timer("A"), b = timer("B"), c = timer("C");
        w.timers.set({a, b, c});
        w.timers.edit("Delete timer", u, [&](auto &l) { l.removeAt(1); });
        w.timers.editItem(c.id, [](auto &t) { t.name = "C changed since"; });
        QCOMPARE(u.undoName(), "Delete timer");
        QVERIFY(u.undo());
        QCOMPARE(names(w.timers), QStringList({"A", "B", "C changed since"}));
        QCOMPARE(u.redoName(), "Delete timer");
        QVERIFY(u.redo());
        QCOMPARE(names(w.timers), QStringList({"A", "C changed since"}));
        QVERIFY(u.undo());
        w.timers.edit("Move timer", u, [](auto &l) { l.move(0, 2); });
        QCOMPARE(names(w.timers), QStringList({"B", "C changed since", "A"}));
        QVERIFY(u.undo());
        QCOMPARE(names(w.timers), QStringList({"A", "B", "C changed since"}));
        QVERIFY(!u.canUndo());
    }
    void whatIsTypedIsOneStep()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        UndoHub u;
        const auto a = timer("A");
        w.timers.set({a});
        for (const auto &n : {"Ab", "Abc", "Abcd"}) w.timers.editItem(a.id, "Rename timer", u, [&](auto &t) { t.name = n; }, "name");
        QCOMPARE(names(w.timers), QStringList{"Abcd"});
        QVERIFY(u.undo());
        QCOMPARE(names(w.timers), QStringList{"A"});
        QVERIFY(!u.canUndo());
        QVERIFY(u.redo());
        QCOMPARE(names(w.timers), QStringList{"Abcd"});
    }
    void whatBelongsTogetherIsOneStep()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        UndoHub u;
        EditedList<TimerSpec> l(w.timers, "timer", u, true);
        const auto a = l.add(timer("A"));
        l.add(timer("A"));
        QCOMPARE(names(w.timers), QStringList({"A", "A 2"}));
        const auto c = l.duplicate(a);
        QVERIFY(c);
        QCOMPARE(names(w.timers), QStringList({"A", "A copy", "A 2"}));
        l.moveBefore(*c, std::nullopt);
        QCOMPARE(names(w.timers), QStringList({"A", "A 2", "A copy"}));
        l.move(*c, -1); l.rename(*c, "  B "); l.rename(*c, " ");
        QCOMPARE(names(w.timers), QStringList({"A", "B", "A 2"}));
        // Two at once.
        u.step([&] { l.rename(a, "One"); l.remove(*c); });
        QCOMPARE(names(w.timers), QStringList({"One", "A 2"}));
        QVERIFY(u.undo()); QCOMPARE(names(w.timers), QStringList({"A", "B", "A 2"}));
        QVERIFY(u.redo()); QCOMPARE(names(w.timers), QStringList({"One", "A 2"}));
        for (int i = 0; i < 6; ++i) QVERIFY(u.undo());
        QCOMPARE(names(w.timers), QStringList{"A"});
        l.remove(a);
        QCOMPARE(names(w.timers), QStringList{"A"}); // the last one stays
    }
    void theLastChangeGoesFirstWhereverItWasMade()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        AppContext context(&w);
        const QString file = dir.filePath("Libraries/Default/Song.pro");
        QVERIFY(files::write(file, ProPresentation("Song").encoded()));
        auto *d = context.documents()->document(file);
        QVERIFY(d);
        auto *u = context.undo();
        d->edit("Rename", [](auto &p) { p.setName("Two"); });
        w.timers.edit("Add timer", *u, [](auto &l) { l.append(timer("T")); });
        d->edit("Rename again", [](auto &p) { p.setName("Three"); });
        QCOMPARE(u->undoName(d), "Rename again"); QVERIFY(u->undo(d)); QCOMPARE(d->content().name(), "Two");
        QCOMPARE(u->undoName(d), "Add timer"); QVERIFY(u->undo(d)); QVERIFY(w.timers.items().isEmpty());
        QCOMPARE(u->undoName(d), "Rename"); QVERIFY(u->undo(d)); QCOMPARE(d->content().name(), "Song");
        QVERIFY(!u->canUndo(d));
        QVERIFY(u->redo(d)); QCOMPARE(d->content().name(), "Two");
        QVERIFY(u->redo(d)); QCOMPARE(w.timers.items().size(), 1);
        QVERIFY(u->redo(d)); QCOMPARE(d->content().name(), "Three");
        QVERIFY(!u->canRedo(d));
    }

    // MARK: Messages
    void aMessageOffersTheWayOut()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        AppContext context(&w);
        auto *n = context.ui()->notices();
        w.timers.edit("Delete timer", *context.undo(), [](auto &l) { l.append(timer("T")); });
        context.postUndoable("Added “T”.");
        QCOMPARE(n->current()["button"].toString(), "Undo"); QVERIFY(!n->current()["isError"].toBool());
        n->act();
        QVERIFY(w.timers.items().isEmpty()); QVERIFY(!n->now());
        w.timers.edit("Add timer", *context.undo(), [](auto &l) { l.append(timer("T")); });
        context.postUndoable("Added “T”.");
        w.timers.edit("Add timer", *context.undo(), [](auto &l) { l.append(timer("U")); });
        QVERIFY(!n->now()); // it would take back something else now
    }
    void aPresentationThatIsNotSavedIsTold()
    {
        QTemporaryDir dir;
        Workspace w(dir.path());
        AppContext context(&w);
        const QString folder = dir.filePath("Libraries/Gone"), file = folder + "/Song.pro";
        QVERIFY(files::write(file, ProPresentation("Song").encoded()));
        auto *d = context.documents()->document(file);
        QVERIFY(d);
        QVERIFY(QFile::remove(file)); QVERIFY(QDir().mkpath(file + "/in the way"));
        d->edit("x", [](auto &p) { p.setName("Changed"); });
        QCOMPARE(context.saveAll(), QList<PresentationDocument *>{d});
        QVERIFY(context.ui()->notices()->now());
        QVERIFY(context.ui()->notices()->now()->text.startsWith("“Song” is not saved."));
        context.ui()->notices()->act();
        QCOMPARE(context.documents()->current(), d);
        QVERIFY(QDir(file).removeRecursively());
        QVERIFY(context.saveAll().isEmpty());
    }

    // MARK: Files
    void kindsOfFiles()
    {
        using K = MediaItem::Kind;
        QCOMPARE(mediafiles::kind("a/b.JPG"), K::Image); QCOMPARE(mediafiles::kind("b.mts"), K::Video); QCOMPARE(mediafiles::kind("b.m4a"), K::Audio);
        QVERIFY(!mediafiles::kind("Song.pro")); QVERIFY(!mediafiles::kind("words.txt")); QVERIFY(!mediafiles::kind("noending"));
        QCOMPARE(mediafiles::item("/x/Walk in.mp3")->playback, PlaybackMode::Stop); QCOMPARE(mediafiles::item("/x/Walk in.mp3")->name, "Walk in");
        QCOMPARE(mediafiles::names(mediafiles::all), "Pictures, videos and sounds"); QCOMPARE(mediafiles::names({K::Audio}), "Sounds");
        for (const auto k : mediafiles::all) for (const auto &e : mediafiles::endings({k})) QCOMPARE(mediafiles::kind("x." + e), k);
    }
};

AMVON_TEST(BaseTests)
#include "BaseTests.moc"
