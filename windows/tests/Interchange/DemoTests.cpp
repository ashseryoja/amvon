#include "FakeWorkspace.h"
#include "Room.h"
#include "Interchange/Backup.h"
#include "Interchange/Files/Bundles.h"
#include "Interchange/Files/Documents.h"
#include "Interchange/Files/FileImport.h"
#include "Interchange/Interface/Model.h"
#include "Interchange/Lyrics.h"
#include <QPainter>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;

/// Fills the folder named by AMVON_DEMO with made-up content, to look at the windows and to open the same files in the Mac app.
class DemoTests : public QObject {
    Q_OBJECT
private slots:
    void make()
    {
        const QString root = qEnvironmentVariable("AMVON_DEMO");
        if (root.isEmpty()) QSKIP("only by hand");
        const QString words = QString::fromUtf16(uR"(River Song

Verse 1
The morning opens like a door
A river runs beside the road
Վերջին աստղը մարում է լուռ
Գետը հոսում է ճամփի մոտ

Chorus
Run, river, run to the open sea
Carry the light of the day with me
Հոսիր, գետ, հոսիր դեպի ծով
Տար ինձ հետ լույսը օրվա

Verse 2
The evening gathers on the hill
The lamps are lit and all is still
Երեկոն իջնում է բլրին
Լամպերը վառ են, ամեն ինչ լուռ է

Chorus
)");
        const Scratch s(root);
        const FakeWorkspace church(s);
        Place c(s(u"Workspace"_s));
        auto &ws = c.ws;
        LyricOptions two;
        two.twoLanguages = true;
        int i = 0;
        for (const auto &n : {u"River Song"_s, u"Morning Light"_s, u"Open the Gates"_s, u"Quiet Harbour"_s}) addPresentation(ws, DeckBuilder({}, ws.groupColors.items()).presentation(n, lyrics::parse(QString(words).replace(u"River Song"_s, n), {}, two)), i++ < 3 ? u"Songs"_s : u"Evening"_s);
        // A picture that is here, and three that are not.
        const QString at = u"Disk/Backgrounds/"_s;
        s.picture(at + u"sky.png"_s, 1280, 720);
        s.picture(at + u"field.png"_s, 1280, 720);
        const QList<std::pair<QString, QStringList>> songs{{u"With sky"_s, {u"/Volumes/Old disk/sky.png"_s, u"/Volumes/Old disk/waves.mp4"_s}}, {u"With field"_s, {u"/Volumes/Old disk/field.jpg"_s, u"/Volumes/Old disk/sky.png"_s}}};
        for (const auto &[n, files] : songs) {
            auto p = DeckBuilder().presentation(n, lyrics::parse(words));
            for (qsizetype k = 0; k < files.size(); ++k) {
                ProAction a(ProAction::Media);
                a.setMedia(ProMedia(QUrl::fromLocalFile(files[k]), files[k].endsWith(u"mp4") ? ProMedia::Content::Video : ProMedia::Content::Image, {1280, 720}));
                p.cues[k].setActions(p.cues[k].actions() + QList{a});
            }
            addPresentation(ws, p, u"Songs"_s);
        }
        Playlist p;
        p.name = u"Sunday, 10:00"_s;
        for (const auto &l : ws.libraries()) if (l.name == u"Songs") for (const auto &f : ws.presentations(l)) { PlaylistItem x; x.name = QFileInfo(f).completeBaseName(); x.content = PlaylistItem::Content::presentation(f); p.items.append(x); }
        ws.playlists.set({p});
        ws.playlists.save();
        Store<InterchangeSettings> st(ws.settingsPath(u"interchange"_s), {InterchangeSettings()});
        BibleShelf shelf(ws);
        shelf.add(gardenText(), u"Made up"_s);
        shelf.list.save();
        shelf.list.flush();
        BackupKeeper keeper(&c.c, &st, &shelf);
        keeper.make(BackupManifest::Kind::Automatic);
        const auto made = keeper.make(BackupManifest::Kind::Manual);
        QFile::remove(s(u"From Windows.amvonbackup"_s));
        QVERIFY(QFile::copy(made.path, s(u"From Windows.amvonbackup"_s)));
        QList<exportrun::Song> all;
        for (const auto &x : exportrun::songs(p)) all.append(x);
        ExportOptions o;
        o.format = ExportOptions::Format::Bundle;
        const auto r = exportrun::run(all, p, o, {}, s(u"From Windows.amvonbundle"_s), &c.c);
        QVERIFY2(r.count(Report::Level::Failed) == 0, qPrintable(r.text()));
        addPresentation(ws, DeckBuilder().presentation(u"Newer song"_s, lyrics::parse(words)), u"Songs"_s);
        QFile::remove(ws.librariesPath() + u"/Songs/Morning Light.pro"_s);
        ws.timers.edit([](auto &l) { TimerSpec t; t.name = u"Break"_s; t.kind = TimerSpec::Kind::countdown(300); l.append(t); });
        ws.timers.save();
        s.write(u"River Song.txt"_s, words);
        s.write(at + u"Notes.txt"_s, words);
        ws.flush();
    }
    /// States a snapshot of a window does not reach: a popover, a chosen tab, options of rarer files, a Bible from a website.
    void states()
    {
        const QString root = qEnvironmentVariable("AMVON_DEMO");
        if (root.isEmpty()) QSKIP("only by hand");
        Room r;
        r.m.shelf.discard = [](const QString &p) { QFile::remove(p); };
        r.start();
        Fonts::load();
        const auto picture = [&](const char *file, const QString &name, QSize size) {
            QQmlComponent q(r.engine.get(), QUrl(u"qrc:/qt/qml/Amvon/Interchange/"_s + QLatin1String(file) + u".qml"_s));
            std::unique_ptr<QObject> o(q.create());
            auto *i = qobject_cast<QQuickItem *>(o.get());
            if (!i) qFatal("%s", qPrintable(q.errorString()));
            if (size.isEmpty()) { i->ensurePolished(); QTest::qWait(30); size = {int(i->width()), int(i->implicitHeight())}; }
            FrameRenderer f(size * 2);
            i->setParentItem(f.root());
            i->setTransformOrigin(QQuickItem::TopLeft);
            i->setScale(2);
            i->setSize(size);
            for (int k = 0; k < 4; ++k) { f.image(steadySeconds()); QTest::qWait(60); }
            if (i->implicitHeight() > size.height() && i->implicitWidth() == size.width()) qInfo() << name << i->implicitHeight();
            QImage out(size * 2, QImage::Format_RGB32);
            out.fill(QColor(11, 11, 11));
            QPainter(&out).drawImage(0, 0, f.image(steadySeconds()));
            QVERIFY(out.save(root + u'/' + name + u".png"_s));
            i->setParentItem(nullptr);
        };
        auto &b = *r.m.bible;
        const QSize size(1000, 640);
        picture("BiblePage", u"empty"_s, size);
        QStringList texts;
        for (const auto &n : {u"a"_s, u"b"_s}) texts.append(r.s.write(n + u".usfm"_s, QString(u"\\id JHN - Text %1\n\\c 1\n\\v 1 River %1"_s).arg(n)));
        bool there = false;
        b.add(texts, [&] { there = true; });
        QVERIFY(Room::until([&] { return there; }));
        r.m.set(u"scripture.versesPerSlide"_s, 2);
        picture("BibleOptions", u"popover"_s, {});
        Playlist p;
        p.name = u"Sunday"_s;
        PlaylistItem x;
        x.name = u"One"_s; x.content = PlaylistItem::Content::presentation(u"/x/One.pro"_s);
        p.items = {x};
        Playlist evening;
        evening.name = u"Evening"_s;
        r.place.ws.playlists.set({p, evening});
        r.pages->setPage(u"export"_s);
        r.pages->exports.setUsesPlaylist(true);
        r.m.set(u"export.format"_s, u"png"_s);
        picture("InterchangeWindow", u"playlist"_s, size);
        QStringList files;
        for (const auto &n : {u"Talk.pptx"_s, u"Photo.png"_s, u"Song.txt"_s, u"Ready.pro"_s, u"Clip.mp4"_s, u"Notes.pdf"_s}) files.append(r.s.write(u"f/"_s + n, "x"_ba));
        r.pages->files.add(files);
        QVERIFY(Room::until([&] { return r.pages->files.count() == 6; }));
        r.pages->setPage(u"files"_s);
        picture("InterchangeWindow", u"mixed"_s, size);
        // Taking a text from a website, and the changes readers made there.
        auto &site = *b.site;
        site.start();
        picture("BiblePage", u"site-address"_s, size);
        r.m.set(u"bibleSite"_s, u"garden.example"_s);
        site.get = [](const QUrl &, qint64, const StopSign &sign) -> BibleSite::Answer { for (int i = 0; i < 900; ++i) { sign.check(); QThread::msleep(10); } return {200, {}}; };
        site.load();
        picture("BiblePage", u"site-loading"_s, size);
        site.cancel();
        FakeSite f;
        f.files[u"garden.example/data/json/b19.json"_s] = R"([["The river runs beside the old road","Trees grow on both sides"],["Morning comes early to the hills","The gate is open","Nobody is in a hurry"]])";
        f.correct({FakeSite::record(u"19_1"_s, QStringList{u"The river runs beside the new road"_s, u"Trees grow on both sides of it"_s}), FakeSite::record(u"19_2"_s, QStringList{u"Morning comes early to the hills"_s, u"The gate is open"_s}), FakeSite::record(u"odd"_s, QStringList{u"x"_s})});
        site.get = f.get();
        const auto wait = [&] { return Room::until([&] { return site.step() != SiteModel::Step::Loading; }); };
        site.load();
        QVERIFY(wait());
        picture("BiblePage", u"site-new"_s, size);
        site.confirm();
        QVERIFY(Room::until([&] { return !site.isOpen(); }));
        const auto info = r.m.shelf.list.items().last();
        site.check(info);
        QVERIFY(wait());
        picture("BiblePage", u"site-same"_s, size);
        f.files.remove(u"garden.example/data/index.js"_s);
        site.get = f.get();
        site.check(info);
        QVERIFY(wait());
        picture("BiblePage", u"site-failed"_s, size);
        site.close();
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join(u'\n')));
    }
    /// Bundles and backups the Mac app has written, and a whole workspace of it, in the folder named by AMVON_FROM_MAC. Tells what became of each.
    void filesOfTheMacApp()
    {
        const QString root = qEnvironmentVariable("AMVON_FROM_MAC");
        if (root.isEmpty()) QSKIP("only by hand");
        const Scratch s;
        int n = 0;
        for (const auto &f : QDir(root).entryInfoList({u"*.amvonbundle"_s, u"*.amvonbackup"_s}, QDir::Files, QDir::Name)) {
            Place c(s(QString::number(++n)));
            Report r;
            try {
                if (f.suffix() == u"amvonbundle") throw bundles::read(f.filePath(), {}, ConflictPolicy::Skip, &c.c);
                Store<InterchangeSettings> st(c.ws.settingsPath(u"interchange"_s), {InterchangeSettings()});
                BibleShelf shelf(c.ws);
                BackupKeeper keeper(&c.c, &st, &shelf);
                const auto b = backups::open(f.filePath());
                QSet<QString> parts;
                for (const auto &p : backups::compare(b, c.ws.root)) if (p.differs()) parts.insert(p.id);
                r = keeper.restore(b, parts);
                QStringList left;
                for (const auto &p : backups::compare(b, c.ws.root)) if (p.differs()) left.append(p.title);
                r.add(left.isEmpty() ? Report::Level::Done : Report::Level::Failed, u"Compared again"_s, left.join(u", "_s));
            } catch (const Report &x) { r = x; } catch (const Failure &e) { r.add(Report::Level::Failed, e.text()); }
            qInfo().noquote() << f.fileName() << u"\n    "_s + r.text().replace(u'\n', u"\n    "_s);
            for (const auto &l : c.ws.libraries()) for (const auto &p : c.ws.presentations(l)) qInfo().noquote() << u"    "_s + l.name << QFileInfo(p).fileName() << opened(p).sequence().size();
        }
        const QString theirs = root + u"/Workspace"_s;
        if (!QFileInfo::exists(theirs)) return;
        // Used as it is: read, saved again, and nothing in the files means anything else than before.
        const QString mine = s(u"Moved"_s);
        filesBelow(theirs, [&](const QFileInfo &x) { const QString p = x.filePath(); s.write(u"Moved/"_s + p.mid(theirs.size() + 1), content(p)); return true; });
        {
            Place c(mine);
            InterchangeModel m(&c.c);
            QVERIFY(!m.shelf.list.items().isEmpty());
            for (const auto &b : m.shelf.list.items()) { const auto t = m.shelf.load(b.id); qInfo().noquote() << b.name << t->bible.books.size(); }
            m.settings.save(); m.shelf.list.save(); c.ws.playlists.save(); c.ws.timers.save(); c.ws.screens.save(); c.ws.looks.save();
            m.settings.flush(); m.shelf.list.flush(); c.ws.flush();
        }
        filesBelow(theirs + u"/Settings"_s, [&](const QFileInfo &x) {
            const QString p = x.filePath();
            const QByteArray a = backups::canonical(content(p)), b = backups::canonical(content(mine + p.mid(theirs.size())));
            if (a != b) qWarning().noquote() << QFileInfo(p).fileName() << u"differs\n"_s << a.left(1500) << u"\n"_s << b.left(1500);
            return true;
        });
    }
};
AMVON_TEST(DemoTests)

#include "DemoTests.moc"
