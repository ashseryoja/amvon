#include "Interchange/Media/Relink.h"
#include "Core/Documents.h"
#include "Interchange/Report.h"
#include "Songs.h"

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using Level = Report::Level;
using Kind = MediaUse::Kind;

namespace {
/// One picture that is gone, used in four places, and one that is there.
struct Lost {
    const QString gone, here;
    QString one;
    Lost(const Scratch &s, Place &c, const QString &gone = u"/Volumes/Gone/bg.png"_s) : gone(gone), here(s.picture(u"outside/lake.png"_s, 320, 180))
    {
        one = addPresentation(c.ws, song(u"One"_s, gone), u"Songs"_s);
        addPresentation(c.ws, song(u"Two"_s, here), u"Songs"_s);
        addPresentation(c.ws, song(u"Three"_s), u"Songs"_s);
        MediaPlaylist l;
        l.name = u"Loops"_s;
        l.items = {MediaItem(u"bg"_s, gone, MediaItem::Kind::Image), MediaItem(u"lake"_s, here, MediaItem::Kind::Image)};
        c.ws.media.set({l});
        PropSpec p;
        p.name = u"Logo"_s;
        const DeckBuilder b;
        p.slide = b.cue({b.picture(QUrl::fromLocalFile(gone), {64, 36})}, {}).slide()->raw.encoded();
        c.ws.props.set({p});
        MacroSpec m;
        m.name = u"Start"_s;
        m.commands = {Command::media(l.items[0])};
        c.ws.macros.set({m});
    }
};
QStringList namesOf(const QList<MediaScan::Item> &l) { QStringList n; for (const auto &i : l) n.append(i.name()); return n; }
QStringList kept(const Workspace &ws) { return QDir(ws.backupsPath()).entryList({u"*.pro"_s}, QDir::Files); }
}

class RelinkTests : public QObject {
    Q_OBJECT
private slots:
    void missingFilesAreFoundAndRelinked_data()
    {
        QTest::addColumn<QString>("gone");
        QTest::newRow("Mac") << u"/Volumes/Gone/bg.png"_s;
        QTest::newRow("Windows") << u"D:/Gone/bg.png"_s;
    }
    void missingFilesAreFoundAndRelinked()
    {
        QFETCH(QString, gone);
        const Scratch s;
        Place c(s(u"W"_s));
        const Lost l(s, c, gone);
        const auto old = content(l.one);
        const auto scan = MediaScan::run(MediaScan::Input(c.ws));
        QCOMPARE(scan.presentations, 3);
        QCOMPARE(scan.items.size(), 2);
        QCOMPARE(namesOf(scan.missing()), QStringList{u"bg.png"_s});
        QCOMPARE(scan.missing()[0].uses, (QList<MediaUse>{{Kind::Presentation, l.one}, {Kind::MediaList, u"Loops"_s}, {Kind::Prop, u"Logo"_s}, {Kind::Macro, u"Start"_s}}));
        QCOMPARE(scan.missing()[0].uses[1].title(), u"“Loops” in the media bin"_s);
        const QString file = s.picture(u"archive/deep/bg.png"_s);
        MediaSearch search;
        search.add(s(u"archive"_s));
        const auto match = search.matches(scan.missing()[0].reference).value(0);
        QCOMPARE(match.quality, MediaSearch::Quality::Confirmed);
        const auto r = relinker::apply({{scan.missing()[0].id(), match.path}}, scan, &c.c);
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        const auto after = MediaScan::run(MediaScan::Input(c.ws));
        QVERIFY(after.missing().isEmpty());
        QCOMPARE(after.items.size(), 2);
        QCOMPARE(c.ws.media.items()[0].items[0].path, file);
        QCOMPARE(c.ws.macros.items()[0].commands[0].item->path, file);
        QCOMPARE(kept(c.ws).size(), 1);
        QCOMPARE(content(c.ws.backupsPath() + u'/' + kept(c.ws)[0]), old);
    }
    void mediaIsGathered()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        const Lost l(s, c);
        addPresentation(c.ws, song(u"Four"_s, s.picture(u"second/lake.png"_s, 10, 10)), u"Songs"_s);
        const auto r = relinker::gather(MediaScan::run(MediaScan::Input(c.ws)), &c.c);
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        QCOMPARE(s.files(u"W/Media"_s), (QStringList{u"lake 2.png"_s, u"lake.png"_s})); // same name, different pictures
        QVERIFY(QFileInfo::exists(l.here));
        const auto scan = MediaScan::run(MediaScan::Input(c.ws));
        for (const auto &i : scan.items) QVERIFY(i.found.isEmpty() || i.found.startsWith(c.ws.mediaPath()));
        QCOMPARE(scan.missing().size(), 1);
        const auto again = relinker::gather(scan, &c.c);
        QCOMPARE(again.lines.size(), 1);
        QCOMPARE(again.lines[0].text, u"All media is already in the workspace"_s);
    }
    void openEditsSurvive()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        const Lost l(s, c);
        auto *d = c.c.documents()->document(l.one);
        d->edit(u"Rename"_s, [](ProPresentation &p) { p.setName(u"Renamed"_s); });
        const auto scan = MediaScan::run(MediaScan::Input(c.ws));
        const QString file = s.picture(u"archive/bg.png"_s);
        relinker::apply({{scan.missing()[0].id(), file}}, scan, &c.c);
        const auto p = opened(l.one);
        QCOMPARE(p.name(), u"Renamed"_s);
        QCOMPARE(medialink::references(p).value(0).path(), file);
        QCOMPARE(c.c.documents()->opened(l.one), d);
    }
    void damagedFilesAndStopping()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        const Lost l(s, c);
        s.write(u"W/Libraries/Songs/Bad.pro"_s, QByteArray("\x0A\xFF\xFF\xFF", 4));
        c.ws.reloadLibraries();
        const auto scan = MediaScan::run(MediaScan::Input(c.ws));
        QCOMPARE(scan.damaged, QStringList{u"Bad"_s});
        StopSign stop;
        stop.stop();
        bool stopped = false;
        try { MediaScan::run(MediaScan::Input(c.ws), stop); } catch (const Stopped &) { stopped = true; }
        QVERIFY(stopped);
        const auto before = content(l.one);
        QVERIFY(relinker::apply({{scan.missing()[0].id(), l.here}}, scan, &c.c, u"x"_s, stop).cancelled);
        QCOMPARE(content(l.one), before);
    }
    void copiesFollowThePolicy()
    {
        using Outcome = safecopy::Outcome; using Result = safecopy::Result;
        const Scratch s;
        const QString a = s.write(u"a/x.txt"_s, QByteArray("new")), b = s.write(u"b/x.txt"_s, QByteArray("old")), folder = s(u"b"_s), backups = s(u"backups"_s), second = s(u"b/x 2.txt"_s);
        QCOMPARE(safecopy::copy(a, folder, {}, ConflictPolicy::Skip, backups), (Result{Outcome::Kept, b}));
        QCOMPARE(content(b), QByteArray("old"));
        QCOMPARE(safecopy::copy(a, folder, {}, ConflictPolicy::KeepBoth, backups), (Result{Outcome::Copied, second}));
        // A second run does not add a third one.
        QCOMPARE(safecopy::copy(a, folder, {}, ConflictPolicy::KeepBoth, backups), (Result{Outcome::Identical, second}));
        QCOMPARE(safecopy::copy(a, folder, {}, ConflictPolicy::Replace, backups), (Result{Outcome::Replaced, b}));
        QCOMPARE(content(b), QByteArray("new"));
        const auto kept = s.files(u"backups"_s);
        QCOMPARE(kept.size(), 1);
        QCOMPARE(content(s(u"backups/"_s + kept[0])), QByteArray("old"));
    }
};
AMVON_TEST(RelinkTests)

#include "RelinkTests.moc"
