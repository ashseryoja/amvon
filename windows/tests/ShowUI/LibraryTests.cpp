#include "Sample.h"
#include "Core/SlideActions.h"
#include "ShowUI/Drops.h"
#include "ShowUI/Menus.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

using namespace amvon;
using namespace amvon::tests;
using Source = LibraryModel::Source;

/// Files and libraries.
class FileTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    ShowModel *m = nullptr;
    LibraryModel *lib = nullptr;
    LibraryFiles *files_ = nullptr;
    Library home() const { return place->ws.libraries().first(); }
    static QStringList names(const QList<LibraryModel::File> &l) { QStringList r; for (const auto &f : l) r.append(f.name); return r; }
    QStringList seen() const { return names(lib->visible()); }
    QStringList fileNames(const Library &l) const { QStringList r; for (const auto &p : place->ws.presentations(l)) r.append(QFileInfo(p).fileName()); r.sort(); return r; }
    static PlaylistItem entry(const QString &name, const QString &path, const std::optional<QString> &arrangement = {}) { PlaylistItem i; i.name = name; i.content = PlaylistItem::Content::presentation(path, arrangement); return i; }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        m = place->model.get();
        lib = &place->lib();
        files_ = &lib->libraries->files;
    }
    void cleanup() { place.reset(); }

    void newPresentationOpensAndNeverOverwrites()
    {
        lib->libraries->create("Song: one/two", home().path, QSizeF(1280, 720));
        auto *d = m->document();
        QVERIFY(d);
        QCOMPARE(QFileInfo(d->path()).fileName(), QStringLiteral("Song- one-two.pro"));
        QCOMPARE(d->content().cues[0].slide()->size().width, 1280.0);
        QCOMPARE(m->selection->count(), 1);
        lib->libraries->create("Song: one/two", home().path, QSizeF(1280, 720));
        QCOMPARE(QFileInfo(m->document()->path()).fileName(), QStringLiteral("Song- one-two 2.pro"));
        QCOMPARE(lib->presentations().size(), 2);
        QString why;
        QVERIFY(!LibraryFiles::clean(" ", &why) && !why.isEmpty());
        QCOMPARE(LibraryFiles::clean("..hidden"), std::optional(QStringLiteral("hidden")));
        // Names Windows keeps for itself.
        QVERIFY(LibraryFiles::clean("con") != QStringLiteral("con"));
        QVERIFY(!LibraryFiles::clean("What?")->contains(u'?'));
    }
    void renamedFilesAreFollowedEverywhere()
    {
        auto *d = place->open(brief("Old", "V:a,b"));
        const QString was = d->path();
        Playlist list;
        list.name = "P";
        list.items = {*Playlists::item(was), entry("My title", was, "X")};
        place->ws.playlists.set({list});
        place->context.commands()->show(d->content().cues[0].id(), d);
        d->edit("Unsaved", [](ProPresentation &p) { p.cues[1].setEnabled(false); });
        const auto to = files_->rename(was, "New");
        QVERIFY(to);
        settle();
        QVERIFY(!QFileInfo::exists(was));
        auto *now = place->context.documents()->current();
        QCOMPARE(QFileInfo(now->path()).fileName(), QStringLiteral("New.pro"));
        QCOMPARE(now->content().name(), QStringLiteral("New"));
        QVERIFY(!now->content().cues[1].isEnabled());
        QVERIFY(files::same(place->live.slide()->document, now->path()));
        QCOMPARE(m->air->liveID(), m->slides->idAt(0));
        const auto items = place->ws.playlists.items()[0].items;
        QCOMPARE(items[0].name, QStringLiteral("New"));
        QCOMPARE(items[1].name, QStringLiteral("My title"));
        QVERIFY(files::same(items[1].content.path, *to) && items[1].content.arrangement == QStringLiteral("X"));
        QVERIFY(!place->context.commands()->run(Command::nextSlide())); // the only other slide is off
        place->open(brief("Taken", "V:a"));
        QString why;
        QVERIFY(!files_->rename(*to, "Taken", &why) && !why.isEmpty() && QFileInfo::exists(*to));
        // Only the size of the letters changes.
        const auto big = files_->rename(*to, "NEW");
        QVERIFY(big);
        QVERIFY(fileNames(home()).contains("NEW.pro"));
    }
    void moveDuplicateAndLibraries()
    {
        const auto other = files_->createLibrary("Second");
        QVERIFY(other);
        QVERIFY(!files_->createLibrary("Second"));
        auto *d = place->open(brief("S", "V:a"));
        const auto to = files_->move(d->path(), *other);
        QVERIFY(to && files::same(QFileInfo(*to).absolutePath(), other->path));
        QVERIFY(files::same(place->context.documents()->current()->path(), *to));
        const auto copy = files_->duplicate(*to);
        QCOMPARE(QFileInfo(*copy).fileName(), QStringLiteral("S copy.pro"));
        const auto a = load(*to), b = load(*copy);
        QVERIFY(a.id() != b.id());
        QCOMPARE(b.name(), QStringLiteral("S copy"));
        QCOMPARE(outline(a), outline(b));
        const auto renamed = files_->renameLibrary(*other, "Third");
        QVERIFY(renamed);
        QCOMPARE(place->ws.presentations(*renamed).size(), 2);
        QVERIFY(place->context.documents()->current()->path().contains("/Third/"));
        QStringList l;
        for (const auto &x : place->ws.libraries()) l.append(x.name);
        QVERIFY(l.contains("Third") && !l.contains("Second"));
    }
    void externalFoldersAreOnlyLinked()
    {
        QTemporaryDir outside;
        QVERIFY(save(brief("Outside", "V:a"), outside.filePath("Outside.pro")));
        files_->addExternal(outside.path());
        files_->addExternal(outside.path());
        const auto external = [&] { QList<Library> l; for (const auto &x : place->ws.libraries()) if (x.isExternal) l.append(x); return l; };
        QCOMPARE(external().size(), 1);
        lib->setSource(Source::library(external()[0].path));
        QTRY_COMPARE(seen(), QStringList{"Outside"});
        lib->libraries->remove(external()[0]);
        QVERIFY(m->questions->sheet().kind == Sheet::Kind::Confirm); // it asks, and says that the files stay
        m->questions->sheet().confirm();
        QCOMPARE(external().size(), 0);
        QVERIFY(QFileInfo::exists(outside.filePath("Outside.pro")));
    }
    void dropsTakeTheWholeSelectionAndLeaveOutsideFilesAlone()
    {
        const auto other = *files_->createLibrary("Second");
        QStringList made;
        for (const auto &n : {"A", "B", "C"}) made.append(files_->create(n, home(), ProSize{1920, 1080})->path());
        lib->refresh();
        lib->setSource(Source::library(home().path));
        QCOMPARE(seen(), (QStringList{"A", "B", "C"}));
        lib->setPicked({lib->visible()[0].path, lib->visible()[1].path});
        QCOMPARE(lib->dropped({made[1]}).size(), 2);
        QCOMPARE(lib->dropped({made[2]}).size(), 1);
        lib->libraries->bring(lib->dropped({made[0]}), other);
        QCOMPARE(place->ws.presentations(other).size(), 2);
        QCOMPARE(seen(), QStringList{"C"});
        QTemporaryDir outside;
        const QString f = outside.filePath("C.pro");
        QVERIFY(save(brief("C", "V:a"), f));
        lib->libraries->bring({f, "/x.txt"}, home());
        QVERIFY(QFileInfo::exists(f));
        QCOMPARE(fileNames(home()), (QStringList{"C 2.pro", "C.pro"}));
    }
    void deletingAsksFirst()
    {
        auto *d = place->open(brief("S", "V:a"));
        lib->libraries->trash({d->path()});
        QVERIFY(m->questions->sheet().kind == Sheet::Kind::Confirm);
        QVERIFY(QFileInfo::exists(d->path()));
        m->questions->dismiss();
        QVERIFY(QFileInfo::exists(d->path()));
    }
    void theRecycleBinKeepsTheFile()
    {
        auto *d = place->open(brief(QStringLiteral("amvon test ") + QUuid::createUuid().toString(QUuid::Id128), "V:a"));
        const QString path = d->path();
        d->edit("Unsaved", [](ProPresentation &p) { p.setName("Last words"); });
        QStringList where;
        QVERIFY(files_->trash({path}, nullptr, &where));
        QVERIFY(!QFileInfo::exists(path) && !place->context.documents()->current());
        if (!where.isEmpty() && QFileInfo::exists(where[0])) { // Windows does not always say where it went
            QCOMPARE(load(where[0]).name(), QStringLiteral("Last words"));
            QFile::remove(where[0]);
        }
        settle(1200);
        QVERIFY(!QFileInfo::exists(path)); // not written again
    }
    void filesAddedByOthersAppear()
    {
        lib->setSource(Source::library(home().path));
        settle(100);
        QVERIFY(lib->visible().isEmpty());
        QVERIFY(save(song("Arrived", {{"V", {"fresh words"}}}), home().path + "/Arrived.pro"));
        QTRY_COMPARE(seen(), QStringList{"Arrived"});
        lib->search->setQuery("fresh");
        QTRY_COMPARE(lib->search->hits().size(), 1);
        QVERIFY(QFile::remove(home().path + "/Arrived.pro"));
        QTRY_VERIFY(seen().isEmpty());
        QTRY_VERIFY(lib->search->hits().isEmpty());
        // A whole library made in the file manager.
        QVERIFY(QDir().mkpath(place->ws.librariesPath() + "/Made outside"));
        QTRY_COMPARE(place->ws.libraries().size(), 2);
    }
    /// The filter at the foot of the list looks at names in one library only.
    void filterNarrowsOneLibraryByName()
    {
        const auto other = *files_->createLibrary("Second");
        for (const auto &n : {QStringLiteral("Morning river"), QStringLiteral("River of light"), QStringLiteral("Ночь"), QStringLiteral("Лёгкий шаг")}) files_->create(n, home(), ProSize{1920, 1080});
        files_->create("River elsewhere", other, ProSize{1920, 1080});
        lib->refresh();
        lib->setSource(Source::library(home().path));
        const auto with = [&](const QString &f) { lib->setFilter(f); return seen(); };
        QCOMPARE(seen().size(), 4);
        QCOMPARE(with("RIVER"), (QStringList{"Morning river", "River of light"}));
        QCOMPARE(with("light riv"), QStringList{"River of light"});
        QCOMPARE(with(QStringLiteral("легк")), QStringList{QStringLiteral("Лёгкий шаг")});
        QCOMPARE(with(" .").size(), 4);
        // A row that goes out of sight is no longer selected, so nothing unseen is deleted with the rest.
        lib->setFilter({});
        QSet<QString> all;
        for (const auto &f : lib->presentations()) all.insert(f.path);
        lib->setPicked(all);
        lib->setFilter("river");
        QCOMPARE(lib->picked().size(), 2);
        QCOMPARE(lib->dropped({lib->visible()[0].path}).size(), 2);
        // New presentations are always seen, and another library starts without a filter.
        lib->libraries->create("Fresh", home().path, QSizeF(1920, 1080));
        QVERIFY(lib->filter().isEmpty() && seen().contains("Fresh"));
        lib->setFilter("river");
        lib->libraries->create("New river", home().path, QSizeF(1920, 1080));
        QCOMPARE(lib->filter(), QStringLiteral("river"));
        QCOMPARE(seen().size(), 3);
        lib->setSource(Source::library(other.path));
        QVERIFY(lib->filter().isEmpty());
        QCOMPARE(seen(), QStringList{"River elsewhere"});
    }
    void openPresentationTakesOutsideChanges()
    {
        auto *d = place->open(brief("S", "V:a"));
        auto other = d->content();
        other.cues[0].setEnabled(false);
        settle(1100);
        QVERIFY(save(other, d->path()));
        QTRY_VERIFY(!d->content().cues[0].isEnabled());
        QVERIFY(d->error().isEmpty());
    }
    /// One changed row is one changed row: the list does not start again under the pointer.
    void listsChangeByRows()
    {
        for (int i = 0; i < 20; ++i) files_->create(QStringLiteral("Song %1").arg(i, 2, 10, QChar(u'0')), home(), ProSize{1920, 1080});
        lib->refresh();
        lib->setSource(Source::library(home().path));
        settle(30);
        QSignalSpy resets(lib->rows, &QAbstractItemModel::modelReset), added(lib->rows, &QAbstractItemModel::rowsInserted), gone(lib->rows, &QAbstractItemModel::rowsRemoved), changed(lib->rows, &QAbstractItemModel::dataChanged);
        QVERIFY(save(brief("Song 05b", "V:a"), home().path + "/Song 05b.pro"));
        lib->refresh();
        QTRY_COMPARE(lib->rows->rowCount(), 21);
        QCOMPARE(added.size(), 1);
        QCOMPARE(added[0][1].toInt(), 6);
        QCOMPARE(resets.size() + gone.size(), 0);
        changed.clear();
        lib->clickRow(3, 0);
        settle();
        lib->clickRow(4, 0);
        settle();
        for (const auto &c : changed) QVERIFY(c[0].toModelIndex().row() >= 3 && c[1].toModelIndex().row() <= 4);
        QCOMPARE(resets.size(), 0);
        QCOMPARE(m->title(), QStringLiteral("Song 04"));
    }
};
AMVON_TEST(FileTests)

/// Playlists: what "next" means, and editing the plan.
class PlaylistTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    ShowModel *m = nullptr;
    LibraryModel *lib = nullptr;
    PresentationDocument *one = nullptr, *two = nullptr;
    QUuid list;
    QList<PlaylistItem> items() const { return lib->plans->find(list)->items; }
    static PlaylistItem make(const QString &name, const PlaylistItem::Content &c) { PlaylistItem i; i.name = name; i.content = c; return i; }
    void open(int i) { lib->open(items()[i], list); settle(); }
    void show(int row) { const auto e = m->slides->list()[row]; m->show(e); }
    QString air() const { return place->onAir(); }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        m = place->model.get();
        lib = &place->lib();
        one = place->open(brief("One", "V:a,b"));
        auto p = brief("Two", "V:c C:d");
        const QString back = order::addArrangement(p, "Back", QStringList{p.groups[1].id(), p.groups[0].id()});
        two = place->open(p);
        list = lib->plans->add("Plan");
        using C = PlaylistItem::Content;
        lib->plans->insert(QList<PlaylistItem>{make("Start", C::header(ProColor::white())), *Playlists::item(one->path()), make("Later", C{}), make("Two", C::presentation(two->path(), back)), make("Two", C::presentation(two->path()))}, list);
        QCOMPARE(items().size(), 5);
    }
    void cleanup() { place.reset(); }

    void goesOnToTheNextEntryAndBack()
    {
        const auto step = [&](int d) { m->step(d); return air(); };
        open(1);
        QCOMPARE(step(1), QStringLiteral("a"));
        QCOMPARE(step(1), QStringLiteral("b"));
        QCOMPARE(step(1), QStringLiteral("d"));
        QCOMPARE(place->context.documents()->current(), two);
        QCOMPARE(lib->runner->openPlace()->item, items()[3].id);
        QCOMPARE(step(1), QStringLiteral("c"));
        QCOMPARE(step(1), QStringLiteral("c"));
        QCOMPARE(lib->runner->openPlace()->item, items()[4].id); // the same file again, in its own order
        QCOMPARE(step(1), QStringLiteral("d"));
        QCOMPARE(step(1), QStringLiteral("d")); // the end of the plan
        QCOMPARE(step(-1), QStringLiteral("c"));
        QCOMPARE(step(-1), QStringLiteral("c"));
        QCOMPARE(lib->runner->openPlace()->item, items()[3].id);
        step(-1);
        QCOMPARE(step(-1), QStringLiteral("b"));
    }
    void staysWhenSwitchedOffOrOpenedByItself()
    {
        lib->open(one->path());
        m->step(1); m->step(1); m->step(1);
        QCOMPARE(air(), QStringLiteral("b"));
        m->options->setContinuesPlaylist(false);
        open(1);
        show(1);
        m->step(1);
        QCOMPARE(air(), QStringLiteral("b"));
    }
    /// A plan of a song, an announcement and a song: Space, and "next" from a remote, go through all of it.
    void announcementsInThePlan_data() { QTest::addColumn<bool>("remote"); QTest::newRow("space") << false; QTest::newRow("remote") << true; }
    void announcementsInThePlan()
    {
        QFETCH(bool, remote);
        auto *news = place->open(brief("News", "V:n,m"));
        lib->setAnnouncement(true, {news->path()});
        lib->plans->insert(QStringList{news->path()}, list, items()[2].id);
        const auto go = [&](int d) { if (remote) place->context.commands()->run(d > 0 ? Command::nextSlide() : Command::previousSlide()); else m->step(d); return air() + u'/' + place->announced(); };
        open(1);
        m->step(1);
        QCOMPARE(go(1), QStringLiteral("b/"));
        QCOMPARE(go(1), QStringLiteral("b/n"));
        QCOMPARE(lib->runner->announcedPlace()->item, items()[2].id);
        QCOMPARE(lib->runner->shownPlace()->item, items()[1].id);
        QCOMPARE(go(1), QStringLiteral("b/m"));
        QCOMPARE(go(-1), QStringLiteral("b/n"));
        go(1);
        QCOMPARE(go(1), QStringLiteral("d/")); // it makes room for the next song
        QCOMPARE(lib->runner->shownPlace()->item, items()[4].id);
        QCOMPARE(go(-1), QStringLiteral("d/m"));
        go(-1);
        QCOMPARE(go(-1), QStringLiteral("b/"));
    }
    void anAnnouncementByItselfDoesNotMoveThePlan()
    {
        auto *news = place->open(brief("News", "V:n"));
        lib->setAnnouncement(true, {news->path()});
        lib->plans->insert(QStringList{news->path()}, list);
        open(1);
        show(1);
        QCOMPARE(air(), QStringLiteral("b"));
        open(5);
        m->step(1);
        QVERIFY(place->live.announcement());
        QCOMPARE(lib->runner->shownPlace()->item, items()[1].id);
        open(1);
        m->step(1);
        QCOMPARE(air(), QStringLiteral("d")); // the song goes on to its own neighbour
        QVERIFY(place->live.announcement());
    }
    void mediaBetweenPresentations()
    {
        const QString file = picture(place->folder.path() + "/m.png");
        lib->plans->insert(QStringList{file}, list, items()[2].id);
        open(1);
        show(1);
        m->step(1);
        QVERIFY(place->live.media() && files::same(place->live.media()->item.path, file) && place->live.media()->item.isForeground);
        QVERIFY(!place->live.slide() && lib->runner->isBetweenPresentations());
        m->step(1);
        QCOMPARE(air(), QStringLiteral("d"));
        QVERIFY(!lib->runner->isBetweenPresentations());
        open(2);
        m->step(-1);
        QCOMPARE(air(), QStringLiteral("b"));
    }
    void editingThePlan()
    {
        QList<QUuid> ids;
        for (const auto &i : items()) ids.append(i.id);
        const auto now = [&] { QList<QUuid> l; for (const auto &i : items()) l.append(i.id); return l; };
        lib->plans->moveItems({ids[0], ids[3]}, list, ids[2]);
        QCOMPARE(now(), (QList<QUuid>{ids[1], ids[0], ids[3], ids[2], ids[4]}));
        QVERIFY(lib->plans->insert(QStringList{one->path()}, list, ids[2], true));
        QCOMPARE(items()[3].id, ids[2]);
        QCOMPARE(items()[3].name, QStringLiteral("One"));
        QCOMPARE(items().size(), 5);
        QVERIFY(!lib->plans->insert(QStringList{"/a.txt"}, list));
        lib->plans->removeItems({ids[0], ids[4]}, list);
        QCOMPARE(items().size(), 3);
        lib->plans->duplicate(*lib->plans->find(list));
        QCOMPARE(lib->plans->all().size(), 2);
        QSet<QUuid> all;
        for (const auto &p : lib->plans->all()) for (const auto &i : p.items) all.insert(i.id);
        QCOMPARE(all.size(), 6);
    }
    void arrangementChosenInAPlanStaysInThePlan()
    {
        const QString back = two->content().arrangements[0].id();
        open(4);
        m->arrangements->use(back);
        QVERIFY(!two->content().selectedArrangementID().has_value());
        QCOMPARE(running(two->content(), two->arrangement()), QStringLiteral("d,c"));
        QCOMPARE(items()[4].content.arrangement, std::optional(back));
        lib->open(two->path());
        QVERIFY(!two->arrangement());
        m->arrangements->use(back);
        QCOMPARE(two->content().selectedArrangementID(), std::optional(back));
        m->arrangements->use(std::nullopt);
        QVERIFY(!two->content().selectedArrangementID().has_value());
    }
    void foldersAndOrder()
    {
        const auto b = lib->plans->add("B"), x = lib->plans->add("X", QStringLiteral("F"));
        const auto order = [&] { QStringList l; for (const auto &p : lib->plans->all()) l.append(p.name + (p.folder ? u'/' + *p.folder : QString())); return l; };
        QCOMPARE(lib->plans->folders(), QStringList{"F"});
        lib->plans->move(b, x, false);
        QCOMPARE(order(), (QStringList{"Plan", "B/F", "X/F"}));
        lib->plans->move(b, x, true);
        QCOMPARE(order(), (QStringList{"Plan", "X/F", "B/F"}));
        lib->plans->move(x, list, false);
        QCOMPARE(order(), (QStringList{"X", "Plan", "B/F"}));
        lib->plans->move(x, std::optional(QStringLiteral("F")));
        QCOMPARE(order(), (QStringList{"Plan", "B/F", "X/F"}));
        lib->plans->move(x, std::nullopt);
        QCOMPARE(order(), (QStringList{"Plan", "B/F", "X"}));
        lib->plans->move(x, list, false);
        settle();
        const auto rows = [&] { QStringList l; for (const auto &r : lib->sources->list()) if (r.kind == u"playlist" || r.kind == u"folder") l.append(r.kind.left(1) + r.name); return l; };
        QCOMPARE(rows(), (QStringList{"pX", "pPlan", "fF", "pB"}));
        lib->plans->toggleFolder("F");
        settle();
        QCOMPARE(rows(), (QStringList{"pX", "pPlan", "fF"}));
        lib->plans->renameFolder("F", std::nullopt);
        QVERIFY(lib->plans->folders().isEmpty());
    }
    /// Above or below another one, into a folder, and entries into another playlist.
    void whatIsDroppedOnTheLists()
    {
        const auto b = lib->plans->add("B"), x = lib->plans->add("X", QStringLiteral("F"));
        const auto order = [&] { QStringList l; for (const auto &p : lib->plans->all()) l.append(p.name + (p.folder ? u'/' + *p.folder : QString())); return l; };
        const auto at = [&](const QString &name) { for (int i = 0; i < lib->sources->list().size(); ++i) if (lib->sources->list()[i].name == name) return i; return -1; };
        lib->setSource(Source::playlist(list));
        settle();
        Cargo c;
        c.kind = QStringLiteral("playlist");
        c.playlist = b;
        DropZone::setCargo(c);
        QCOMPARE(lib->drop->takes(at("Plan"), c.kind), 2);
        QCOMPARE(lib->drop->takes(at("B"), c.kind), 0);
        QCOMPARE(lib->drop->takes(at("F"), c.kind), 1);
        lib->drop->dropOnSource(at("Plan"), false, false);
        QCOMPARE(order(), (QStringList{"B", "Plan", "X/F"}));
        settle();
        lib->drop->dropOnSource(at("Plan"), true, false);
        QCOMPARE(order(), (QStringList{"Plan", "B", "X/F"}));
        settle();
        lib->drop->dropOnSource(at("F"), false, false);
        QCOMPARE(order(), (QStringList{"Plan", "X/F", "B/F"}));
        settle();
        c = {};
        c.kind = QStringLiteral("entries");
        c.entries = {items()[1].id};
        DropZone::setCargo(c);
        QCOMPARE(lib->drop->takes(at("Plan"), c.kind), 0);
        QCOMPARE(lib->drop->takes(at("X"), c.kind), 1);
        lib->drop->dropOnSource(at("X"), false, true);
        QCOMPARE(items().size(), 5);
        QCOMPARE(lib->plans->find(x)->items.size(), 1);
        QVERIFY(lib->plans->find(x)->items[0].id != items()[1].id);
        lib->drop->dropOnSource(at("X"), false, false);
        QCOMPARE(items().size(), 4);
        QCOMPARE(lib->plans->find(x)->items.size(), 2);
        // A song held over a placeholder fills it; two songs, or a place between the rows, add to the plan.
        c = {};
        c.kind = QStringLiteral("things");
        c.files = {two->path()};
        DropZone::setCargo(c);
        QCOMPARE(items()[1].name, QStringLiteral("Later"));
        QVERIFY(lib->drop->fills(1, c.kind) && !lib->drop->fills(2, c.kind));
        lib->drop->dropOnRow(1, false);
        QCOMPARE(items().size(), 5);
        QCOMPARE(items()[2].name, QStringLiteral("Later"));
        settle();
        lib->drop->dropOnRow(2, true);
        QCOMPARE(items().size(), 5);
        QCOMPARE(items()[2].name, QStringLiteral("Two"));
        c.files.append(one->path());
        DropZone::setCargo(c);
        QVERIFY(!lib->drop->fills(2, c.kind));
        DropZone::setCargo({});
    }
    /// Ctrl+Z takes back what was changed last: in the plans, or in the open presentation.
    void changesOfPlansAreTakenBack()
    {
        auto *undo = place->context.undo();
        const auto names = [&] { QStringList l; for (const auto &i : items()) l.append(i.name); return l; };
        const QStringList all = names();
        open(1);
        const auto id = [&](int i) { return items()[i].id; };
        lib->plans->removeItems({id(0), id(3)}, list);
        QCOMPARE(names(), (QStringList{"One", "Later", "Two"}));
        QCOMPARE(place->context.ui()->notices()->current().value("text").toString(), QStringLiteral("2 entries removed."));
        one->edit("Disable", [](ProPresentation &p) { p.cues[0].setEnabled(false); });
        undo->undo(one);
        QVERIFY(one->content().cues[0].isEnabled());
        QCOMPARE(names().size(), 3);
        undo->undo(one);
        QCOMPARE(names(), all);
        undo->redo(one);
        QCOMPARE(names().size(), 3);
        undo->undo(one);
        lib->plans->moveItems({id(0)}, list, id(2));
        lib->plans->renameFolder("nowhere", std::nullopt);
        lib->plans->setColor(ProColor(1, 0, 0), id(1), list);
        QCOMPARE(names(), (QStringList{"One", "Start", "Later", "Two", "Two"}));
        undo->undo(one);
        QVERIFY(items()[1].content.color == ProColor::white());
        undo->undo(one);
        QCOMPARE(names(), all);
        // A playlist that was deleted comes back with everything in it.
        lib->plans->remove(*lib->plans->find(list));
        m->questions->answer();
        QVERIFY(!lib->plans->find(list));
        undo->undo(one);
        QCOMPARE(names(), all);
        // And the order of the slides follows when the choice of it is taken back.
        const QString back = two->content().arrangements[0].id();
        open(4);
        m->arrangements->use(back);
        QCOMPARE(running(two->content(), two->arrangement()), QStringLiteral("d,c"));
        undo->undo(two);
        settle();
        QCOMPARE(items()[4].content.arrangement, std::optional<QString>());
        QCOMPARE(running(two->content(), two->arrangement()), QStringLiteral("c,d"));
    }
    /// The list never points at a song whose slides are not here.
    void theChosenRowIsWhatIsOpen()
    {
        const auto chosen = [&] { settle(); QStringList l; for (const auto &r : lib->rows->list()) if (r.picked) l.append(r.name); return l; };
        lib->setSource(Source::library(place->main()));
        settle();
        lib->refresh();
        QTRY_COMPARE(lib->rows->rowCount(), 2);
        lib->clickRow(0, 0);
        QCOMPARE(chosen(), QStringList{"One"});
        // Opened from elsewhere, for example with the button that goes to what is on air.
        place->context.documents()->setCurrent(two);
        QCOMPARE(chosen(), QStringList{"Two"});
        lib->setSource(Source::playlist(list));
        QCOMPARE(chosen(), QStringList());
        lib->clickRow(3, 0);
        QCOMPARE(chosen(), QStringList{"Two"});
        lib->open(one->path());
        QCOMPARE(chosen(), QStringList());
        // Next song of the plan: the row goes along.
        open(1);
        m->step(1); m->step(1); m->step(1);
        QCOMPARE(air(), QStringLiteral("d"));
        QCOMPARE(chosen(), QStringList{"Two"});
        QCOMPARE(lib->picked().size(), 1);
        // Looking into a library and back.
        lib->setSource(Source::library(place->main()));
        lib->setSource(Source::playlist(list));
        QCOMPARE(chosen(), QStringList{"Two"});
    }
    /// The library or playlist looked at last, and folders that are folded, in the words of the Mac app.
    void whereOneWasIsRemembered()
    {
        lib->plans->add("X", QStringLiteral("F"));
        lib->plans->toggleFolder("F");
        lib->setSource(Source::playlist(list));
        place->ws.flush();
        m->options->finish();
        const auto file = [&] { QFile f(place->folder.path() + "/Settings/show.json"); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll())[0].toObject() : QJsonObject(); };
        QCOMPARE(file()["source"].toObject()["playlist"].toObject()["_0"].toString(), list.toString(QUuid::WithoutBraces).toUpper());
        QCOMPARE(file()["closedFolders"].toArray(), QJsonArray{"F"});
        Workspace again(place->folder.path());
        AppContext c(&again);
        ShowModel fresh(&c);
        QCOMPARE(fresh.library->currentPlaylist() ? fresh.library->currentPlaylist()->name : QString(), QStringLiteral("Plan"));
        for (const auto &r : fresh.library->sources->list()) QVERIFY(r.name != u"X");
        QTRY_COMPARE(fresh.library->rows->rowCount(), 5);
        // A playlist that is gone: the first library, as ever.
        again.playlists.set({});
        QVERIFY(fresh.library->library());
        ListSource s;
        QVERIFY(s.fromJson(QJsonObject{{"library", QJsonObject{{"_0", "file:///Users/me/Songs%20and%20more/"}}}}));
        QVERIFY(s.kind == ListSource::Kind::Library && s.path.endsWith(QStringLiteral("/Songs and more")));
        QVERIFY(!s.fromJson(QJsonObject{{"library", 3}}));
    }
    void savedWithTheWorkspace()
    {
        m->options->setSize(300);
        place->ws.flush();
        m->options->finish();
        Workspace again(place->folder.path());
        QCOMPARE(again.playlists.items(), place->ws.playlists.items());
        AppContext c(&again);
        QCOMPARE(ShowModel(&c).options->size(), 300.0);
    }
    void pickingRows()
    {
        lib->setSource(Source::playlist(list));
        settle();
        const auto id = [&](int i) { return items()[i].id.toString(QUuid::WithoutBraces).toUpper(); };
        lib->clickRow(1, 0);
        QCOMPARE(m->title(), QStringLiteral("One"));
        lib->clickRow(3, int(Qt::ShiftModifier));
        QCOMPARE(lib->picked().size(), 3);
        QCOMPARE(m->title(), QStringLiteral("One"));
        lib->clickRow(2, int(Qt::ControlModifier));
        QCOMPARE(lib->picked().size(), 2);
        QCOMPARE(lib->itemsOf(3).size(), 2);
        QCOMPARE(lib->itemsOf(0).size(), 1);
        QVERIFY(lib->picked().contains(id(1)) || lib->picked().contains(id(1).toLower()));
    }
    void missingFilesAreMarked()
    {
        lib->plans->insert(QList<PlaylistItem>{make("Lost", PlaylistItem::Content::presentation("/nowhere/Lost.pro"))}, list);
        lib->setSource(Source::playlist(list));
        QTRY_VERIFY(lib->rows->list().last().missing);
        QVERIFY(!lib->rows->list()[1].missing);
    }
};
AMVON_TEST(PlaylistTests)

/// Words of every slide.
class SearchTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    SearchIndex index;
    QStringList paths() const { return place->ws.presentations(place->ws.libraries().first()); }
    QStringList names(const QString &q) const { QStringList l; for (const auto &h : index.search(q)) l.append(h.name); return l; }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        for (const auto &p : {song("Morning river", {{"Verse", {"Light is walking\non the stones", "Every window"}}}), song("Harbour", {{"Verse", {"Ships in the morning light"}}}), song(QStringLiteral("Утренний свет"), {{"Verse", {QStringLiteral("Тихий свет, ещё один день")}}}),
                              song(QStringLiteral("Լույս"), {{"Verse", {QStringLiteral("Առավոտ լուսո")}}}), song(QStringLiteral("Café"), {{"V", {QStringLiteral("Don’t stop")}}})})
            QVERIFY(save(p, place->main() + u'/' + p.name() + ".pro"));
        QVERIFY(index.update(paths()));
    }
    void cleanup() { place.reset(); }
    void findsNamesAndWordsInAnyScript()
    {
        QCOMPARE(names("morning"), (QStringList{"Morning river", "Harbour"}));
        QCOMPARE(names("walking stones"), QStringList{"Morning river"});
        QCOMPARE(names(QStringLiteral("еще ОДИН")), QStringList{QStringLiteral("Утренний свет")});
        QCOMPARE(names(QStringLiteral("առավոտ")), QStringList{QStringLiteral("Լույս")});
        QCOMPARE(names("cafe"), QStringList{QStringLiteral("Café")});
        QCOMPARE(names("dont stop"), QStringList{QStringLiteral("Café")});
        QCOMPARE(names("light window"), QStringList{"Morning river"});
        QVERIFY(names("nothing here").isEmpty() && names(" ,").isEmpty());
        const auto h = index.search("on the stones");
        QCOMPARE(h[0].slide, 1);
        QCOMPARE(h[0].snippet, QStringLiteral("on the stones"));
        QVERIFY(!h[0].cue.isEmpty());
    }
    void followsChangedAndDeletedFiles()
    {
        const QString path = place->main() + "/Harbour.pro";
        QVERIFY(save(song("Harbour", {{"V", {"Completely new sentence"}}}), path));
        QVERIFY(index.update(paths()));
        QVERIFY(names("ships").isEmpty());
        QCOMPARE(names("new sentence").size(), 1);
        QVERIFY(QFile::remove(path));
        QVERIFY(index.update(paths()));
        QVERIFY(names("sentence").isEmpty());
        QCOMPARE(index.count(), 4);
    }
    void hitsOpenTheRightSlide()
    {
        place->ws.reloadLibraries();
        auto &lib = place->lib();
        lib.refresh();
        lib.search->setQuery("every window");
        QTRY_COMPARE(lib.search->hits().size(), 1);
        lib.clickFound(0);
        settle();
        QCOMPARE(place->model->title(), QStringLiteral("Morning river"));
        QCOMPARE(place->model->selection->ids(), Cues{place->model->slides->idAt(1)});
        QVERIFY(!place->live.slide());
    }
    /// The words are read off the RTF directly, with everything a file may hold.
    void wordsOfAnRtf()
    {
        QCOMPARE(SearchIndex::words(R"({\rtf1\ansi\ansicpg1252{\fonttbl{\f0 Arial;}}{\colortbl;\red255\green255\blue255;}\f0 One\par two \'e9 \u1078 ? {\*\hidden gone}three})"), QStringLiteral("One\ntwo é ж three"));
        for (const auto &t : {QStringLiteral("Plain"), QStringLiteral("Ещё два\nслова"), QStringLiteral("Լույս {} \\ end")}) QCOMPARE(SearchIndex::words(rtf(t)), t);
    }
};
AMVON_TEST(SearchTests)

/// What the menus offer and what their rows do.
class MenuTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    std::unique_ptr<Menus> menus;
    ShowModel *m = nullptr;
    PresentationDocument *one = nullptr, *two = nullptr;
    /// "Group/Only this slide/Verse"
    static std::optional<MenuRow> row(MenuRows l, const QString &path)
    {
        std::optional<MenuRow> r;
        for (const auto &t : path.split(u'/')) { r.reset(); for (const auto &x : std::as_const(l)) if (x.title == t) r = x; if (!r) return r; l = r->items; }
        return r;
    }
    static bool choose(const MenuRows &l, const QString &path) { const auto r = row(l, path); if (!r || !r->run || !r->enabled) return false; r->run(); return true; }
    static QStringList titles(const MenuRows &l) { QStringList r; for (const auto &x : l) r.append(x.kind == MenuRow::Line ? QStringLiteral("-") : x.title); return r; }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        m = place->model.get();
        menus = std::make_unique<Menus>(m);
        one = place->open(brief("One", "V:a,b,e"));
        two = place->open(brief("Two", "V:c"));
    }
    void cleanup() { menus.reset(); place.reset(); }

    void aFileInTheListBecomesAnAnnouncement()
    {
        const QStringList u{one->path()};
        const auto on = [&](const QStringList &l) { const auto x = menus->presentations(l); return QString(row(x, "Main slides")->checked ? "main" : "") + (row(x, "Announcements")->checked ? "news" : ""); };
        QCOMPARE(on(u), QStringLiteral("main"));
        QVERIFY(choose(menus->presentations(u), "Announcements"));
        QVERIFY(one->content().isAnnouncement() && load(one->path()).isAnnouncement());
        QCOMPARE(on(u), QStringLiteral("news"));
        QCOMPARE(on({one->path(), two->path()}), QString()); // some are, some are not
        QVERIFY(choose(menus->presentations({one->path(), two->path()}), "Main slides"));
        QVERIFY(!one->content().isAnnouncement() && !two->content().isAnnouncement());
    }
    void mediaOnASlide()
    {
        m->media->attach({MediaItem("v", "/nowhere/v.mov", MediaItem::Kind::Video)}, m->slides->idAt(0));
        m->rebuild();
        const auto l = row(menus->slide(m->slides->idAt(0)), "Video")->items;
        QVERIFY(row(l, "Loop endlessly")->checked && !row(l, "Play the next one"));
        QVERIFY(choose(l, "Stretch to fill") && choose(l, "Play once and hold"));
        m->rebuild();
        const auto now = m->media->of({two->content().cues[0].id()})[0];
        QVERIFY(now.scaling == MediaScaling::Stretch && mediaEnd(now) == MediaEnd::Hold);
    }
    void theMenuOfASlide()
    {
        place->context.documents()->setCurrent(one);
        settle();
        const auto open = [&](int i) { return menus->slide(m->slides->idAt(i)); };
        QCOMPARE(titles(open(1)), (QStringList{"Show now", "Show as announcement", "-", "Quick edit", "Edit slide", "Add slide after", "Cut", "Copy", "Paste after", "Duplicate slide", "Delete slide", "Disable", "-", "Group", "Label", "Hot key…", "Transition", "Auto-advance…", "-", "Add action"}));
        QVERIFY(choose(open(1), "Show now"));
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        place->ws.groupColors.set({kind("Verse 2", ProColor(0, 1, 0)), kind("Bridge", ProColor(1, 0, 0))});
        QVERIFY(choose(open(1), "Group/Verse 2"));
        m->rebuild();
        QCOMPARE(outline(one->content()), QStringLiteral("V:a Verse 2:b,e"));
        QVERIFY(choose(open(2), "Group/Only this slide/Bridge"));
        m->rebuild();
        QCOMPARE(outline(one->content()), QStringLiteral("V:a Verse 2:b Bridge:e"));
        // With several slides selected the words say so, and all of them change.
        m->selection->select(m->slides->idAt(0));
        m->clickRow(1, Qt::ShiftModifier, 1);
        QVERIFY(row(open(0), "Duplicate slides") && row(open(2), "Duplicate slide"));
        QVERIFY(choose(open(0), "Disable"));
        m->rebuild();
        QVERIFY(!m->slides->list()[0].info->isEnabled && !m->slides->list()[1].info->isEnabled && m->slides->list()[2].info->isEnabled);
        QVERIFY(!row(open(0), "Show now")->enabled && row(open(0), "Enable"));
        QVERIFY(choose(open(2), "Transition/Zoom"));
        QVERIFY(choose(open(2), "Add action/Clear/Props"));
        m->rebuild();
        QVERIFY(m->slides->list()[2].info->transition->kind == Transition::Kind::Zoom);
        QVERIFY(row(open(2), "Actions on this slide"));
        QVERIFY(choose(open(2), "Hot key…"));
        QVERIFY(m->questions->sheet().kind == Sheet::Kind::HotKey);
        m->questions->sheet().chosen(ProKey::code("K"));
        m->rebuild();
        QCOMPARE(m->slides->list()[2].info->cue.hotKey(), ProKey::code("K"));
    }
    void groupsAndArrangements()
    {
        place->context.documents()->setCurrent(one);
        settle();
        QVERIFY(choose(menus->slide(m->slides->idAt(0)), "Group/Rename group…"));
        QCOMPARE(m->questions->sheet().text, QStringLiteral("V"));
        m->questions->sheet().name("Verse 1");
        m->rebuild();
        QCOMPARE(outline(one->content()), QStringLiteral("Verse 1:a,b,e"));
        QVERIFY(choose(menus->slide(m->slides->idAt(0)), "Group/Duplicate group"));
        QVERIFY(choose(menus->build("arrangement"), "New arrangement…"));
        m->questions->sheet().name("Sunday");
        m->rebuild();
        QCOMPARE(m->arrangements->name(), QStringLiteral("Sunday"));
        QCOMPARE(place->shown(), QStringLiteral("a,b,e,a,b,e"));
        QVERIFY(choose(menus->build("chip", 0), "Repeat"));
        m->rebuild();
        QCOMPARE(m->slides->count(), 9);
        QVERIFY(choose(menus->build("arrangementActions"), "Delete arrangement"));
        m->rebuild();
        QCOMPARE(m->slides->count(), 6);
        QVERIFY(row(menus->build("arrangement"), "Group order")->checked);
    }
    void theMenusOfTheSidebar()
    {
        auto &lib = place->lib();
        const auto list = lib.plans->add("Plan");
        lib.plans->insert(QStringList{one->path(), two->path()}, list);
        lib.setSource(Source::playlist(list));
        settle();
        QVERIFY(choose(menus->build("row", 0), "Insert before/Heading…"));
        m->questions->sheet().name("Start");
        settle();
        QCOMPARE(lib.rows->list()[0].name, QStringLiteral("Start"));
        QVERIFY(row(menus->build("row", 0), "Colour"));
        // Files that are added before a row land there.
        desktop::answer = [this](const desktop::Choice &) { return QStringList{picture(place->folder.path() + "/dawn.png")}; };
        QVERIFY(choose(menus->build("row", 1), "Insert before/Media…"));
        settle();
        QCOMPARE(lib.rows->list()[1].name, QStringLiteral("dawn"));
        desktop::answer = {};
        lib.removeRow(1);
        settle();
        QVERIFY(choose(menus->build("row", 2), "Remove from playlist"));
        settle();
        QCOMPARE(lib.rows->rowCount(), 2);
        int plan = -1, home = -1;
        for (int i = 0; i < lib.sources->list().size(); ++i) { if (lib.sources->list()[i].kind == u"playlist") plan = i; if (lib.sources->list()[i].kind == u"library") home = i; }
        QCOMPARE(titles(menus->build("source", home)), (QStringList{"New presentation…", desktop::revealTitle(), "Rename…", "-", "Move to Recycle Bin…"}));
        QVERIFY(choose(menus->build("source", plan), "Move to folder/New folder…"));
        m->questions->sheet().name("Autumn");
        QCOMPARE(lib.plans->folders(), QStringList{"Autumn"});
        QVERIFY(row(menus->presentations({one->path()}), "Add to playlist/Plan"));
        QVERIFY(row(menus->presentations({one->path()}), "Move to Recycle Bin…")->danger);
    }
    /// What QML gets: plain values and numbers.
    void rowsRunByNumber()
    {
        const auto l = menus->rows("view");
        QCOMPARE(l.size(), 5);
        QVERIFY(m->options->clickShows());
        for (const auto &v : l) if (v.toMap()["title"].toString() == u"Click shows the slide") menus->run(v.toMap()["id"].toInt());
        settle();
        QVERIFY(!m->options->clickShows());
        menus->run(999);
    }
};
AMVON_TEST(MenuTests)
#include "LibraryTests.moc"
