#include "FakeWorkspace.h"
#include "Room.h"
#include "Interchange/Files/Bundles.h"
#include "Interchange/Module.h"
#include "Render/SlideRenderer.h"
#include <QPainter>
#include <QPdfWriter>
#include <QSignalSpy>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;

namespace {
QStringList names(const QString &folder) { return QDir(folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name); }
const QString words = QString::fromUtf16(u"River Song\n\nVerse 1\nThe morning opens\nA river runs\n\nChorus\nRun, river, run\n");
}

class InterchangeWindowTests : public QObject {
    Q_OBJECT
private slots:
    void theModuleRegistersItsPlaces()
    {
        const Scratch s;
        Place p(s());
        auto &ui = *p.c.ui();
        auto module = makeInterchange();
        module->activate(&p.c);
        const auto ids = [&](const char *slot) { QStringList l; for (const auto &v : ui.entries(QLatin1String(slot))) l.append(v.toMap().value(u"id"_s).toString()); return l; };
        QCOMPARE(ids("window"), QStringList{u"interchange"_s});
        QCOMPARE(ids("mode"), QStringList{u"bible"_s});
        QCOMPARE(ids("settings"), QStringList{u"interchange"_s});
        QVERIFY(ui.finders.contains(u"bible"_s));
        QSignalSpy opened(&ui, &UIRegistry::windowRequested);
        int files = 0;
        for (const auto &i : ui.menuItems()) if (i.menu == u"File") { ++files; if (i.title.startsWith(u"Find missing")) i.action(); }
        QCOMPARE(files, 8);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened[0][0].toString(), u"interchange"_s);
        // A chord chart as PDF for a stage screen: the first page as a picture.
        { QPdfWriter w(s(u"chart.pdf"_s)); w.setPageSize(QPageSize(QPageSize::A4)); w.setPageMargins({}); QPainter q(&w); q.fillRect(QRect(0, 0, w.width(), w.height() / 2), Qt::red); }
        const QImage chart = ImageCache::shared().image(s(u"chart.pdf"_s));
        QVERIFY(chart.height() > 1500 && chart.height() > chart.width());
        QVERIFY(chart.pixelColor(chart.width() / 2, chart.height() / 4).red() > 200 && chart.pixelColor(chart.width() / 2, chart.height() / 4).blue() < 60);
        QVERIFY(chart.pixelColor(chart.width() / 2, chart.height() * 3 / 4).blue() > 240);
        module->finish();
    }
    void everyPageOpensAndSaysWhatItIsFor()
    {
        Room r;
        QVERIFY(r.show("InterchangeWindow"));
        const QList<std::pair<QString, QString>> pages{{u"propresenter"_s, u"From ProPresenter"_s}, {u"text"_s, u"Slides appear here"_s}, {u"files"_s, u"Drop files here"_s}, {u"export"_s, u"Export"_s}, {u"media"_s, u"Missing media"_s}, {u"backups"_s, u"No backups yet"_s}};
        QCOMPARE(r.pages->pages().size(), pages.size());
        for (const auto &[id, text] : pages) {
            r.pages->setPage(id);
            QVERIFY2(Room::until([&] { return r.words().contains(text); }), qPrintable(id + u": "_s + r.words().join(u" · "_s)));
        }
        r.pages->setPage(u"nowhere"_s);
        QCOMPARE(r.pages->page(), u"backups"_s);
        QVERIFY(r.show("InterchangeSettings"));
        QVERIFY(r.words().contains(u"Automatic backups"_s));
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void pastedTextBecomesSlidesAsItIsTyped()
    {
        Room r;
        auto &d = r.pages->draft;
        r.pages->setPage(u"text"_s);
        r.show("InterchangeWindow");
        d.setProperty("text", u"First line\nsecond\n\nthird"_s);
        QVERIFY(Room::until([&] { return d.count() == 2; }));
        QCOMPARE(d.name(), u"First line"_s);
        d.setProperty("title", u" Own "_s);
        QCOMPARE(d.name(), u"Own"_s);
        // Only the slide that changed is another one.
        const auto before = d.slides()->rows();
        d.setProperty("text", u"First line\nsecond\n\nfourth"_s);
        QVERIFY(Room::until([&] { return d.slides()->rows()[1].key != before[1].key; }));
        QCOMPARE(d.slides()->rows()[0].key, before[0].key);
        // The rules on the page count at once.
        r.m.set(u"lyrics.linesPerSlide"_s, 1);
        QVERIFY(Room::until([&] { return d.count() == 3; }));
        d.create();
        const auto done = r.report(u"text"_s);
        QCOMPARE(done.count(Report::Level::Failed), 0);
        QVERIFY(Room::until([&] { return d.text.isEmpty() && d.count() == 0; }));
        const auto files = r.place.ws.presentations(r.place.ws.libraries().first());
        QCOMPARE(files.size(), 1);
        QCOMPARE(QFileInfo(files[0]).completeBaseName(), u"Own"_s);
        QCOMPARE(opened(files[0]).sequence().size(), 3);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    /// A count is typed as it is said, and a word stands there for none.
    void countsAreTyped()
    {
        Room r;
        r.pages->setPage(u"text"_s);
        r.show("InterchangeWindow");
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(r.w.get(), &in);
        QQuickItem *field = nullptr;
        std::function<void(QQuickItem *)> look = [&](QQuickItem *i) { if (i->isVisible() && i->property("label").toString() == u"Lines per slide" && i->property("count").isValid()) field = i; for (auto *x : i->childItems()) look(x); };
        look(r.w->contentItem());
        QVERIFY(field);
        const auto type = [&](const QString &t) { field->forceActiveFocus(); QTest::qWait(10); QMetaObject::invokeMethod(field, "selectAll"); QTest::keyClick(r.w.get(), Qt::Key_Delete); for (const auto x : t) { QKeyEvent e(QEvent::KeyPress, x.unicode(), {}, QString(x)); QCoreApplication::sendEvent(r.w.get(), &e); } QTest::keyClick(r.w.get(), Qt::Key_Return); };
        const auto step = [&] { field->forceActiveFocus(); QTest::keyClick(r.w.get(), Qt::Key_Up); };
        const auto lines = [&] { return r.m.options().lyrics.linesPerSlide; };
        QCOMPARE(field->property("placeholderText").toString(), u"As written"_s);
        type(u"3"_s); QCOMPARE(lines(), 3); QCOMPARE(field->property("text").toString(), u"3"_s);
        type(u"12"_s); QCOMPARE(lines(), 12); // not 1 and then 2
        type(u"40"_s); QCOMPARE(lines(), 12); QCOMPARE(field->property("text").toString(), u"12"_s);
        type({}); QCOMPARE(lines(), 0); QCOMPARE(field->property("text").toString(), QString());
        step(); QCOMPARE(lines(), 0); // nothing to step from
        // The same in the choices of the Bible, where a long way would be many clicks.
        look = [&](QQuickItem *i) { if (i->isVisible() && i->property("caption").toString() == u"letters") field = i; for (auto *x : i->childItems()) look(x); };
        field = nullptr; r.show("BibleOptions", {376, 700}); look(r.w->contentItem()); QVERIFY(field);
        const auto letters = [&] { return r.m.bible->options().longest; };
        type(u"260"_s); QCOMPARE(letters(), 260);
        step(); QCOMPARE(letters(), 280);
        type({}); QCOMPARE(letters(), 0); QCOMPARE(field->property("placeholderText").toString(), u"Never"_s);
        if (const auto to = qEnvironmentVariable("AMVON_WRITTEN"); !to.isEmpty()) { type(u"260"_s); r.w->grabWindow().save(to + u"/bible-options.png"_s); }
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void textFromAFile()
    {
        Room r;
        r.reply = {r.s.write(u"in/River.txt"_s, words)};
        r.pages->draft.load();
        QVERIFY(Room::until([&] { return r.pages->draft.count() == 2; }));
        QCOMPARE(r.pages->draft.name(), u"River"_s);
        r.reply = {r.s(u"in/absent.txt"_s)};
        r.pages->draft.load();
        QVERIFY(Room::until([&] { return r.pages->job(u"text"_s)->hasReport(); }));
        QCOMPARE(r.report(u"text"_s).count(Report::Level::Failed), 1);
        QCOMPARE(r.pages->draft.count(), 2);
    }
    void filesAreGatheredAndImported()
    {
        Room r;
        auto &f = r.pages->files;
        r.pages->setPage(u"files"_s);
        r.show("InterchangeWindow");
        r.s.write(u"in/River.txt"_s, words);
        r.s.write(u"in/Ready.pro"_s, song(u"Ready"_s).encoded());
        r.s.picture(u"in/sky.png"_s);
        r.s.write(u"in/broken.pdf"_s, "nothing"_ba);
        const QString film = r.s.write(u"clip.mp4"_s, "xx"_ba);
        f.drop({QUrl::fromLocalFile(r.s(u"in"_s)), QUrl::fromLocalFile(film), QUrl(u"https://example.org/a.txt"_s)});
        QVERIFY(Room::until([&] { return f.count() == 5; }));
        QVERIFY(f.hasText() && f.hasPictures() && f.hasReady() && !f.hasPowerPoint());
        QCOMPARE(r.column(f.files(), 4), (QStringList{u"false"_s, u"false"_s, u"false"_s, u"false"_s, u"true"_s}));
        // Twice the same file is one file.
        r.reply = {film};
        f.choose();
        QTest::qWait(60);
        QCOMPARE(f.count(), 5);
        for (const auto &x : f.files()->rows()) if (x.values[0].toString() == u"clip.mp4") { f.remove(x.key); break; }
        QCOMPARE(f.count(), 4);
        QTest::qWait(40);
        QVERIFY(r.words().contains(u"River.txt"_s));
        f.start();
        const auto done = r.report(u"files"_s);
        QCOMPARE(done.count(Report::Level::Failed), 1);
        QVERIFY2(done.count(Report::Level::Done) == 3, qPrintable(done.text()));
        QCOMPARE(f.count(), 0);
        QVERIFY(Room::until([&] { return r.words().contains(u"Done"_s); }));
        QCOMPARE(r.place.ws.presentations(r.place.ws.libraries().first()).size(), 3);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void aWorkspaceOfProPresenter()
    {
        Room r;
        const FakeWorkspace church(r.s);
        auto &x = r.pages->source;
        r.reply = {r.s(u"nowhere"_s)};
        x.choose();
        QVERIFY(!x.problemText().isEmpty());
        QVERIFY(!x.isReady());
        r.reply = {church.source.root};
        x.choose();
        QVERIFY(Room::until([&] { return x.isReady(); }));
        QVERIFY(x.problemText().isEmpty());
        QVERIFY(x.libraries().size() >= 1);
        QCOMPARE(x.chosenLibraries().size(), x.libraries().size());
        r.show("InterchangeWindow");
        const QString left = x.libraries().first().toMap().value(u"name"_s).toString();
        QVERIFY(r.words().contains(left));
        x.toggleLibrary(left);
        QVERIFY(!x.chosenLibraries().contains(left));
        const auto before = fingerprint(church.source.root);
        x.start();
        const auto done = r.report(u"propresenter"_s);
        QCOMPARE(done.count(Report::Level::Failed), 0);
        QVERIFY(!done.cancelled);
        QStringList libraries;
        for (const auto &l : r.place.ws.libraries()) if (!r.place.ws.presentations(l).isEmpty()) libraries.append(l.name);
        QVERIFY(!libraries.contains(left));
        QCOMPARE(libraries.size(), x.libraries().size() - 1);
        QCOMPARE(fingerprint(church.source.root), before);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void exportingChosenSongsAndAPlaylist()
    {
        Room r;
        auto &ws = r.place.ws;
        QStringList paths;
        for (const auto &n : {u"One"_s, u"Two"_s, u"Another"_s}) paths.append(addPresentation(ws, song(n), n == u"Another" ? u"Evening"_s : u"Songs"_s));
        Playlist p;
        p.name = u"Sunday"_s;
        for (const auto &f : {paths[1], paths[0]}) { PlaylistItem i; i.name = u"x"_s; i.content = PlaylistItem::Content::presentation(f); p.items.append(i); }
        ws.playlists.set({p});
        auto &e = r.pages->exports;
        r.pages->setPage(u"export"_s);
        r.show("InterchangeWindow");
        QVERIFY2(r.words().contains(u"Another"_s), qPrintable(r.words().join(u" · "_s)));
        QVERIFY(!e.isReady());
        e.toggleLibrary(u"Songs"_s);
        QCOMPARE(e.chosenCount(), 2);
        e.toggleLibrary(u"Songs"_s);
        QCOMPARE(e.chosenCount(), 0);
        e.setSearch(u"tw"_s);
        QCOMPARE(r.column(e.songs(), 1), (QStringList{u"Songs"_s, u"Two"_s}));
        e.toggleLibrary(u"Songs"_s);
        QCOMPARE(e.chosenCount(), 1);
        e.setSearch({});
        e.toggle(paths[2]);
        QCOMPARE(e.chosenCount(), 2);
        // What is gone cannot be chosen any more, and what is new is there.
        const QString extra = addPresentation(ws, song(u"Extra"_s), u"Songs"_s);
        ws.reloadLibraries();
        QVERIFY(Room::until([&] { return r.column(e.songs(), 1).contains(u"Extra"_s); }));
        e.toggle(extra);
        QCOMPARE(e.chosenCount(), 3);
        QVERIFY(QFile::remove(extra));
        ws.reloadLibraries();
        QVERIFY(Room::until([&] { return e.chosenCount() == 2; }));
        QDir().mkpath(r.s(u"out"_s));
        r.m.set(u"export.format"_s, u"text"_s);
        r.reply = {r.s(u"out"_s)};
        e.start();
        QCOMPARE(r.report(u"export"_s).count(Report::Level::Failed), 0);
        QCOMPARE(names(r.s(u"out"_s)), (QStringList{u"Another.txt"_s, u"Two.txt"_s}));
        // A playlist as one file, which is asked for by its name.
        r.pages->job(u"export"_s)->close();
        e.setUsesPlaylist(true);
        QVERIFY(e.isReady());
        r.m.set(u"export.format"_s, u"bundle"_s);
        r.reply = {r.s(u"out/Sunday.amvonbundle"_s)};
        r.asked.clear();
        e.start();
        QCOMPARE(r.asked, QStringList{u"Export|Sunday.amvonbundle"_s});
        QCOMPARE(r.report(u"export"_s).count(Report::Level::Failed), 0);
        QVERIFY(QFileInfo(r.reply[0]).size() > 0);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void missingMediaIsSearchedAndRelinked()
    {
        Room r;
        const QString path = addPresentation(r.place.ws, song(u"With sky"_s, u"/Volumes/Old disk/sky.png"_s), u"Songs"_s);
        r.s.picture(u"Disk/a/sky.png"_s);
        auto &x = r.pages->media;
        r.pages->setPage(u"media"_s);
        r.show("InterchangeWindow");
        QVERIFY(Room::until([&] { return x.isScanned(); }));
        QCOMPARE(x.count(), 1);
        QCOMPARE(x.chosenCount(), 0);
        QVERIFY(Room::until([&] { return r.words().contains(u"sky.png"_s); }));
        r.reply = {r.s(u"Disk"_s)};
        x.search();
        QVERIFY(Room::until([&] { return x.chosenCount() == 1 && !r.pages->job(u"media"_s)->isRunning(); }));
        QCOMPARE(r.m.options().mediaFolders, r.reply);
        // Left as it is, and picked by hand.
        const QString id = x.missing()->keyAt(0);
        x.choose(id, {});
        QCOMPARE(x.chosenCount(), 0);
        r.reply = {r.s(u"Disk/a/sky.png"_s)};
        x.pick(id);
        QCOMPARE(x.chosenCount(), 1);
        x.relink();
        const auto done = r.report(u"media"_s);
        QVERIFY2(done.count(Report::Level::Done) == 1 && done.count(Report::Level::Failed) == 0, qPrintable(done.text()));
        // Closing the report looks again by itself, because what was found before is out of date.
        r.pages->job(u"media"_s)->close();
        QVERIFY(Room::until([&] { return x.isScanned() && !r.pages->job(u"media"_s)->isRunning(); }));
        QVERIFY2(x.count() == 0, qPrintable(r.column(x.missing(), 1).join(u' ')));
        QCOMPARE(x.outsideCount(), 1);
        x.gather();
        QCOMPARE(r.report(u"media"_s).count(Report::Level::Failed), 0);
        QVERIFY(QFileInfo::exists(r.place.ws.mediaPath()));
        QVERIFY(!content(path).contains("Disk/a/sky.png"));
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void backupsAreMadeComparedAndRestored()
    {
        Room r;
        auto &x = r.pages->backups;
        const QString one = addPresentation(r.place.ws, song(u"One"_s), u"Songs"_s);
        r.pages->setPage(u"backups"_s);
        r.show("InterchangeWindow");
        x.makeNow();
        QCOMPARE(r.report(u"backups"_s).count(Report::Level::Done), 1);
        r.pages->job(u"backups"_s)->close();
        QVERIFY(Room::until([&] { return x.count() == 1 && x.isCompared(); }));
        QVERIFY(x.parts().isEmpty());
        QVERIFY(QFile::remove(one));
        const QString made = x.selected();
        x.select({}); x.select(made);
        QVERIFY(Room::until([&] { return x.isCompared() && !x.parts().isEmpty(); }));
        QCOMPARE(x.parts().size(), 1);
        QCOMPARE(x.parts()[0].toMap().value(u"detail"_s).toString(), u"1 missing now"_s);
        QCOMPARE(x.chosenParts().size(), 1);
        QTest::qWait(40);
        QVERIFY(r.words().contains(u"1 missing now"_s));
        // Nothing chosen: nothing happens.
        const QString part = x.chosenParts().first();
        x.toggle(part);
        x.restore();
        QVERIFY(!r.pages->job(u"backups"_s)->isRunning());
        x.toggle(part);
        x.restore();
        QCOMPARE(r.report(u"backups"_s).count(Report::Level::Failed), 0);
        QVERIFY(QFileInfo::exists(one));
        r.pages->job(u"backups"_s)->close();
        // A file that is no backup says so and changes nothing.
        r.reply = {r.s.write(u"wrong.amvonbackup"_s, "nothing"_ba)};
        x.openFile();
        QVERIFY(Room::until([&] { return r.pages->job(u"backups"_s)->hasReport(); }));
        QCOMPARE(r.report(u"backups"_s).count(Report::Level::Failed), 1);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void aFolderFromAnotherComputer()
    {
        Room r;
        { Place other(r.s(u"Copied"_s)); addPresentation(other.ws, song(u"From there"_s), u"Songs"_s); other.ws.flush(); }
        const auto before = fingerprint(r.s(u"Copied"_s));
        auto &x = r.pages->backups;
        r.pages->setPage(u"backups"_s);
        r.show("InterchangeWindow");
        r.reply = {r.s(u"Copied"_s)};
        x.openFolder();
        QVERIFY(Room::until([&] { return x.count() == 1 && x.isCompared() && !r.pages->job(u"backups"_s)->isRunning(); }));
        QCOMPARE(r.column(x.files(), 1), QStringList{u"From a folder"_s});
        x.restore();
        QCOMPARE(r.report(u"backups"_s).count(Report::Level::Failed), 0);
        QVERIFY(QFileInfo::exists(r.place.songs(u"From there.pro"_s)));
        QCOMPARE(fingerprint(r.s(u"Copied"_s)), before);
        // Not such a folder.
        r.pages->job(u"backups"_s)->close();
        QDir().mkpath(r.s(u"Holiday"_s));
        r.reply = {r.s(u"Holiday"_s)};
        x.openFolder();
        QVERIFY(Room::until([&] { return r.pages->job(u"backups"_s)->hasReport(); }));
        QCOMPARE(r.report(u"backups"_s).count(Report::Level::Failed), 1);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    void aTaskIsStopped()
    {
        Room r;
        auto *j = r.pages->job(u"files"_s);
        r.pages->setPage(u"files"_s);
        r.show("InterchangeWindow");
        std::atomic_int rounds = 0;
        j->run(u"Counting"_s, [&](const ProgressReport &p, const StopSign &) -> std::optional<Report> { for (;; ++rounds) { tell(p, u"Counting"_s, rounds, 100000); QThread::msleep(1); } });
        QVERIFY(Room::until([&] { return r.words().contains(u"Counting"_s); }));
        QVERIFY(Room::until([&] { return j->part() >= 0 && !j->count().isEmpty(); }));
        j->cancel();
        QVERIFY(r.report(u"files"_s).cancelled);
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
};
AMVON_TEST(InterchangeWindowTests)

#include "WindowTests.moc"
