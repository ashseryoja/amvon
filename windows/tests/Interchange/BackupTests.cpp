#include "Interchange/Backup.h"
#include "Interchange/Settings.h"
#include <QJsonDocument>
#include <QJsonObject>
#include "Interchange/Bible/BibleShelf.h"
#include "Interchange/Zip.h"
#include "Core/Documents.h"
#include "Songs.h"

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using Level = Report::Level;
using Kind = BackupManifest::Kind;

namespace {
struct Kept : Place {
    Store<InterchangeSettings> st;
    BibleShelf shelf;
    BackupKeeper k;
    explicit Kept(const QString &root) : Place(root), st(ws.settingsPath(u"interchange"_s), {InterchangeSettings()}), shelf(root), k(&c, &st, &shelf) { shelf.discard = [](const QString &p) { return QFile::remove(p); }; }
    QString add(const QString &name) { return addPresentation(ws, song(name), u"Songs"_s); }
    void sunday(const QString &path)
    {
        Playlist p;
        p.name = u"Sunday"_s;
        PlaylistItem i;
        i.name = u"One"_s;
        i.content = PlaylistItem::Content::presentation(path);
        p.items = {i};
        ws.playlists.set({p});
    }
    void pause() { TimerSpec t; t.name = u"Break"_s; t.kind = TimerSpec::Kind::countdown(60); ws.timers.set({t}); }
    int count(Kind kind) const { int n = 0; for (const auto &b : k.files()) n += b.manifest.kind == kind; return n; }
};
const backups::Part *part(const QList<backups::Part> &l, const QString &title) { for (const auto &p : l) if (p.title == title) return &p; return nullptr; }
QSet<QString> all(const QList<backups::Part> &l) { QSet<QString> s; for (const auto &p : l) s.insert(p.id); return s; }
}

class BackupTests : public QObject {
    Q_OBJECT
private slots:
    void settingsSurviveUnknownAndMissingFields()
    {
        InterchangeSettings o;
        QVERIFY(json::read(QJsonValue(QJsonDocument::fromJson(R"({"backupLimit":5,"future":1,"backupSchedule":"sometimes"})").object()), o));
        QCOMPARE(o.backupLimit, 5);
        QVERIFY(o.backupSchedule == InterchangeSettings::Schedule::Daily);
        QVERIFY(o.lyrics == LyricOptions());
        InterchangeSettings x, back;
        x.lyrics.twoLanguages = true;
        x.exports.format = ExportOptions::Format::Pdf;
        x.scripture.versesPerSlide = 3;
        QVERIFY(json::read(json::write(x), back));
        QVERIFY(back == x);
    }
    void aBackupHoldsTheWorkspace()
    {
        const Scratch s;
        Kept w(s(u"W"_s));
        const QString one = w.add(u"One"_s);
        s.picture(u"W/Media/big.png"_s);
        w.pause();
        const auto b = w.k.make(Kind::Manual);
        const ZipReader z(b.path);
        QCOMPARE(z.data(u"Libraries/Songs/One.pro"_s), content(one));
        QVERIFY(z.entry(u"Settings/timers.json"_s));
        QVERIFY(!z.entry(u"Media/big.png"_s));
        for (const auto &e : z.entries()) QVERIFY(!e.name.startsWith(u"Backups"));
        QCOMPARE(b.manifest.presentations, 1);
        QVERIFY(w.k.files() == QList<BackupFile>{b});
        QCOMPARE(QFileInfo(b.path).path(), s(u"W/Backups/Workspace"_s));
        for (const auto &p : backups::compare(b, w.ws.root)) QVERIFY2(!p.differs(), qPrintable(p.title));
        QVERIFY(b.created().isValid() && b.created().secsTo(QDateTime::currentDateTimeUtc()) < 60);
        w.st.edit([](auto &l) { l[0].backupIncludesMedia = true; });
        QVERIFY(ZipReader(w.k.make(Kind::Manual).path).entry(u"Media/big.png"_s));
    }
    void scheduleAndLimit()
    {
        const Scratch s;
        Kept w(s(u"W"_s));
        w.add(u"One"_s);
        w.st.edit([](auto &l) { l[0].backupLimit = 3; });
        QVERIFY(w.k.runIfDue());
        QVERIFY(!w.k.runIfDue()); // not yet
        const auto tomorrow = QDateTime::currentDateTimeUtc().addSecs(90000);
        QVERIFY(!w.k.runIfDue(tomorrow)); // time, but nothing changed
        w.add(u"Two"_s);
        QVERIFY(w.k.runIfDue(tomorrow));
        w.st.edit([](auto &l) { l[0].backupSchedule = InterchangeSettings::Schedule::Off; });
        w.add(u"Three"_s);
        QVERIFY(!w.k.runIfDue(tomorrow));
        const auto mine = w.k.make(Kind::Manual);
        for (int i = 0; i < 4; ++i) w.k.make(Kind::Automatic);
        QCOMPARE(w.count(Kind::Automatic), 3);
        QVERIFY(w.k.files().contains(mine)); // made by hand stays
        w.k.remove(mine.path);
        QVERIFY(!w.k.files().contains(mine) && !QFileInfo::exists(mine.path));
    }
    void restoringShowsAndPutsBack()
    {
        const Scratch s;
        QString other;
        {
            Kept w(s(u"W"_s));
            const QString one = w.add(u"One"_s), two = w.add(u"Two"_s);
            const auto first = content(one);
            w.pause();
            w.sunday(one);
            other = s.write(u"W/Settings/other-module.json"_s, "[1]"_ba);
            const auto b = w.k.make(Kind::Manual);
            // Life goes on: one song is edited in an open document, one deleted, one added, a list and somebody's settings change.
            auto *d = w.c.documents()->document(one);
            d->edit(u"x"_s, [](ProPresentation &p) { p.setName(u"Changed"_s); });
            QVERIFY(d->save());
            QVERIFY(QFile::remove(two));
            const QString three = w.add(u"Three"_s);
            const auto changed = content(one);
            w.ws.timers.set({});
            w.ws.timers.save();
            s.write(u"W/Settings/other-module.json"_s, "[2]"_ba);
            const auto parts = backups::compare(b, w.ws.root);
            const auto *songs = part(parts, u"Presentations"_s);
            QVERIFY(songs);
            QCOMPARE(songs->missing, QStringList{u"Songs/Two"_s});
            QCOMPARE(songs->changed, QStringList{u"Songs/One"_s});
            QCOMPARE(songs->onlyHere, 1);
            QVERIFY(part(parts, u"Timers"_s)->differs());
            QVERIFY(!part(parts, u"Playlists"_s)->differs());
            QVERIFY(part(parts, u"Other Module"_s)->differs());

            const auto r = w.k.restore(b, {u"Libraries"_s, u"Settings/timers.json"_s, u"Settings/other-module.json"_s});
            QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
            QCOMPARE(content(one), first);
            QVERIFY(QFileInfo::exists(two));
            QVERIFY(QFileInfo::exists(three)); // newer things stay
            QCOMPARE(d->content().name(), u"One"_s);
            QCOMPARE(w.ws.timers.items().value(0).name, u"Break"_s);
            QCOMPARE(content(other), "[1]"_ba);
            QVERIFY(r.text().contains(u"Quit and open Amvon again"));
            // The state before the restore can be brought back as well.
            QCOMPARE(w.count(Kind::BeforeRestore), 1);
            for (const auto &f : w.k.files()) if (f.manifest.kind == Kind::BeforeRestore) QCOMPARE(ZipReader(f.path).data(u"Libraries/Songs/One.pro"_s), changed);
            QVERIFY(w.k.restore(b, {u"Libraries"_s}).text().contains(u"already the same"));
            s.write(u"W/Settings/other-module.json"_s, "[3]"_ba); // that part of the program saves its old state at the end
        }
        QCOMPARE(content(other), "[1]"_ba);
    }
    void aBackupMovesToAnotherPlace()
    {
        const Scratch s;
        Kept a(s(u"A"_s)), b(s(u"B"_s));
        a.sunday(a.add(u"One"_s));
        const auto f = a.k.make(Kind::Manual);
        const auto r = b.k.restore(f, all(backups::compare(f, b.ws.root)));
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        const QString path = b.ws.playlists.items().value(0).items.value(0).content.path;
        QCOMPARE(path, s(u"B/Libraries/Songs/One.pro"_s));
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(b.ws.looks.find(b.c.live()->look()));
        for (const auto &p : backups::compare(f, b.ws.root)) QVERIFY2(!p.differs(), qPrintable(p.title));
    }
    /// Lists written on a Mac or on Windows, in the folder of somebody else.
    void pathsOfAnotherComputer_data()
    {
        QTest::addColumn<QString>("root");
        QTest::addColumn<QString>("slash");
        QTest::newRow("Mac") << u"/Users/anna/Library/Application Support/Amvon"_s << u"/"_s;
        QTest::newRow("Windows") << u"C:/Users/Anna/Documents/Amvon"_s << u"/"_s;
        QTest::newRow("Windows, its own way") << u"C:/Users/Anna/Documents/Amvon"_s << u"\\"_s;
    }
    void pathsOfAnotherComputer()
    {
        QFETCH(QString, root);
        QFETCH(QString, slash);
        const QString song = (root + u"/Libraries/Songs/One.pro"_s).replace(u'/', slash);
        const QJsonArray l{QJsonObject{{u"path"_s, song}, {u"n"_s, 1.5}, {u"text"_s, u"/and so on"_s}, {u"other"_s, u"/Volumes/Disk/film.mov"_s}}};
        const auto o = QJsonDocument::fromJson(backups::localised(QJsonDocument(l).toJson(), root, u"/here/Amvon"_s)).array()[0].toObject();
        QCOMPARE(o[u"path"_s].toString(), u"/here/Amvon/Libraries/Songs/One.pro"_s);
        QCOMPARE(o[u"other"_s].toString(), u"/Volumes/Disk/film.mov"_s);
        QCOMPARE(o[u"text"_s].toString(), u"/and so on"_s);
        QCOMPARE(o[u"n"_s].toDouble(), 1.5);
        const Scratch s;
        s.write(u"W/Settings/playlists.json"_s, QJsonDocument(l).toJson());
        QCOMPARE(backups::formerRoot(s(u"W"_s)), root);
    }
    void aCopiedWorkspaceFolder()
    {
        const Scratch s;
        Kept a(s(u"A"_s)), b(s(u"B"_s));
        const QString old = u"/Users/anna/Library/Application Support/Amvon"_s;
        a.add(u"One"_s);
        a.sunday(old + u"/Libraries/Songs/One.pro"_s);
        a.pause();
        a.ws.flush();
        QVERIFY(backups::looksLikeWorkspace(a.ws.root));
        QVERIFY(!backups::looksLikeWorkspace(s(u"A/Settings"_s)));
        const auto before = fingerprint(a.ws.root);
        const auto f = backups::fromWorkspace(a.ws.root, s(u"temporary"_s));
        QCOMPARE(f.manifest.root, old);
        const auto r = b.k.restore(f, all(backups::compare(f, b.ws.root)));
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        QCOMPARE(b.ws.playlists.items().value(0).items.value(0).content.path, s(u"B/Libraries/Songs/One.pro"_s));
        QCOMPARE(b.ws.timers.items().size(), 1);
        QCOMPARE(fingerprint(a.ws.root), before);
        QCOMPARE(failure([&] { backups::fromWorkspace(s(u"B"_s) + u"/Settings"_s, s(u"temporary"_s)); }), Failure(Failure::Kind::NoWorkspace, u"Settings"_s));
    }
    void orderOfSetsDoesNotCount()
    {
        auto same = [](const char *a, const char *b) { return backups::canonical(a) == backups::canonical(b); };
        QVERIFY(same(R"([{"id":"A","layers":["x","y"]}])", R"([{"layers":["y","x"],"id":"A"}])"));
        QVERIFY(same(R"({"s":["A",{"n":1},"B",{"n":2}]})", R"({"s":["B",{"n":2},"A",{"n":1}]})"));
        QVERIFY(!same(R"([{"n":1},{"n":2}])", R"([{"n":2},{"n":1}])"));
        QVERIFY(!same(R"({"s":["A",{"n":1},"B",{"n":2}]})", R"({"s":["A",{"n":2},"B",{"n":1}]})"));
        QVERIFY(!same("[1]", "[2]"));
        QVERIFY(same("[0.1]", "[0.10000000000000001]"));
    }
    void damagedBackups()
    {
        using F = Failure::Kind;
        const Scratch s;
        Kept w(s(u"W"_s));
        const QString one = w.add(u"One"_s);
        const auto b = w.k.make(Kind::Manual);
        const auto good = content(b.path), before = content(one);
        const QString half = s.write(u"half.amvonbackup"_s, good.left(good.size() / 2));
        QCOMPARE(failure([&] { backups::open(half); }), Failure(F::NotAnArchive));
        const QString other = zipped(s, {{u"a"_s, {}}}, u"other.amvonbackup"_s);
        QCOMPARE(failure([&] { backups::open(other); }), Failure(F::Unreadable, u"other.amvonbackup"_s));
        const QString evil = s.write(u"evil.amvonbackup"_s, QByteArray(good).replace("Libraries/Songs/One.pro", "../../../../ngs/One.pro"));
        QVERIFY(failure([&] { backups::open(evil); }));
        const QString newer = zipped(s, {{u"backup.json"_s, R"({"format":"amvon-backup","version":9})"}}, u"newer.amvonbackup"_s);
        QCOMPARE(failure([&] { backups::open(newer); }), Failure(F::Newer, u"newer.amvonbackup"_s));
        auto bad = good; // the first file no longer matches its checksum
        const auto at = bad.indexOf(QByteArray("PK\x01\x02", 4)) + 16;
        bad[at] = char(bad[at] ^ 1);
        const auto f = backups::open(s.write(u"bad.amvonbackup"_s, bad));
        const auto r = w.k.restore(f, {u"Libraries"_s});
        QVERIFY2(r.count(Level::Failed) == 1, qPrintable(r.text()));
        QCOMPARE(content(one), before);
        s.write(u"W/Backups/Workspace/junk.amvonbackup"_s, "x"_ba);
        w.k.refresh();
        QCOMPARE(w.k.files().size(), 2);
    }
};
AMVON_TEST(BackupTests)

#include "BackupTests.moc"
