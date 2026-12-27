#include "Interchange/Files/Bundles.h"
#include "Interchange/Files/Documents.h"
#include "Interchange/Files/Exporter.h"
#include "Interchange/Files/FileImport.h"
#include "Interchange/Media/MediaLink.h"
#include "Songs.h"
#include <QJsonDocument>
#include <QJsonArray>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using Kind = Failure::Kind;
using Level = Report::Level;
using Format = ExportOptions::Format;

static QByteArray changed(QByteArray d, const QByteArray &from, const QByteArray &to) { return d.replace(from, to); }

class ExportTests : public QObject {
    Q_OBJECT
private slots:
    void textWithGroups()
    {
        const auto p = song();
        QCOMPARE(exporter::text(p), u"[Verse 1]\none\ntwo\nմեկ\n\nthree\n\n[Chorus]\nfour\n"_s);
        QCOMPARE(exporter::text(p, false, false), u"one\ntwo\nմեկ\n\nthree\n\nfour\n\nhidden\n"_s);
        const auto back = lyrics::parse(exporter::text(p));
        QCOMPARE(back.sections.size(), 2);
        QCOMPARE(back.sections[0].name, u"Verse 1"_s);
        QCOMPARE(back.sections[1].name, u"Chorus"_s);
        QCOMPARE(back.slideCount(), 3);
    }
    void backgroundStaysUntilReplaced()
    {
        const Scratch s;
        const QString u = s.picture(u"bg.png"_s);
        const auto e = exporter::slides(song({}, u), {}, {}, s());
        QCOMPARE(e.size(), 3);
        QStringList groups;
        for (const auto &x : e) { QVERIFY(files::same(x.media, u)); groups.append(x.group); }
        QCOMPARE(groups, (QStringList{u"Verse 1"_s, u"Verse 1"_s, u"Chorus"_s}));
    }
    void picturesInAFolder()
    {
        const Scratch s;
        const QString u = s.picture(u"bg.png"_s, 64, 36, Qt::red);
        ExportOptions o;
        o.format = Format::Png;
        o.width = 480;
        auto make = [&] { return elsewhere([&] { return exporter::pictures(exporter::slides(song(u"Sample"_s, u), {}, {}, s()), u"Sample"_s, s(), o, s(u"Media"_s)); }); };
        const QString f = make();
        const QStringList names{u"001 Verse 1.png"_s, u"002 Verse 1.png"_s, u"003 Chorus.png"_s};
        QCOMPARE(s.files(u"Sample"_s), names);
        QCOMPARE(QFileInfo(f).fileName(), u"Sample"_s);
        QCOMPARE(mediafacts::pictureSize(f + u'/' + names[0]), ProSize(480, 270));
        QVERIFY(QImage(f + u'/' + names[0]).pixelColor(3, 3).red() > 200);
        o.transparent = true;
        const QString g = make();
        QCOMPARE(QFileInfo(g).fileName(), u"Sample 2"_s);
        QCOMPARE(QImage(g + u'/' + names[0]).pixelColor(3, 3).alpha(), 0);
        QCOMPARE(failure([&] { exporter::pictures({}, u"None"_s, s(), {}, s()); }), Failure(Kind::Empty, u"None"_s));
        // Stopped in the middle, nothing is left behind.
        StopSign stop;
        bool stopped = false;
        try { exporter::pictures(exporter::slides(song(), {}, {}, s()), u"Half"_s, s(), o, s(), stop, [&](const Progress &p) { if (p.done == 1) stop.stop(); }); } catch (const Stopped &) { stopped = true; }
        QVERIFY(stopped);
        QCOMPARE(s.files(), (QStringList{u"Sample"_s, u"Sample 2"_s, u"bg.png"_s}));
    }
    void pdfPages()
    {
        const Scratch s;
        const auto slides = exporter::slides(song(), {}, {}, s());
        ExportOptions o;
        o.format = Format::Pdf;
        o.width = 640;
        exporter::pdf(slides, u"Sample"_s, s(u"one.pdf"_s), o, s());
        const auto size = [](const QString &path, int page) { const QImage i = PdfPages::open(path)->page(page, 960); return i.size(); };
        QCOMPARE(PdfPages::open(s(u"one.pdf"_s))->count(), 3);
        QCOMPARE(size(s(u"one.pdf"_s), 0), QSize(960, 540));
        // The slide fills its page: light letters on black, and no white edge.
        const QImage page = PdfPages::open(s(u"one.pdf"_s))->page(0, 960);
        for (const QPoint p : {QPoint(1, 1), QPoint(958, 1), QPoint(1, 538), QPoint(958, 538)}) QVERIFY2(page.pixelColor(p).value() < 40, qPrintable(page.pixelColor(p).name()));
        o.perPage = 2;
        exporter::pdf(slides, u"Sample"_s, s(u"two.pdf"_s), o, s());
        QCOMPARE(PdfPages::open(s(u"two.pdf"_s))->count(), 2);
        const QImage sheet = PdfPages::open(s(u"two.pdf"_s))->page(0, 842);
        QCOMPARE(sheet.size(), QSize(595, 842));
        QVERIFY(sheet.pixelColor(5, 5).value() > 240); // paper stays white
        QCOMPARE(s.files(), (QStringList{u"one.pdf"_s, u"two.pdf"_s}));
        QCOMPARE(failure([&] { exporter::pdf({}, u"None"_s, s(u"none.pdf"_s), o, s()); }), Failure(Kind::Empty, u"None"_s));
    }
};
AMVON_TEST(ExportTests)

namespace {
/// A workspace with one song that uses a picture and a macro, and a playlist.
struct Source {
    Place a;
    QString path;
    Playlist list;
    MacroSpec macro;
    explicit Source(const Scratch &s) : a(s(u"A"_s))
    {
        const QString u = s.picture(u"elsewhere/bg.png"_s);
        TimerSpec timer;
        timer.name = u"Break"_s;
        a.ws.timers.set({timer});
        macro.name = u"Lights"_s;
        macro.commands = {Command::timer(timer.id, Command::TimerCommand::Start)};
        MacroSpec unused;
        unused.name = u"Unused"_s;
        a.ws.macros.set({macro, unused});
        path = addPresentation(a.ws, song(u"Song"_s, u, macro.id), u"Songs"_s);
        list.name = u"Sunday"_s;
        using C = PlaylistItem::Content;
        auto item = [&](const QString &n, const C &c) { PlaylistItem i; i.name = n; i.content = c; list.items.append(i); };
        item(u"Start"_s, C::header(ProColor::white()));
        item(u"Song"_s, C::presentation(path, std::nullopt));
        item(u"bg"_s, C::media(u));
        a.ws.playlists.set({list});
        a.ws.flush();
    }
    BundleSource bundle(const QString &name, const QStringList &songs, const std::optional<Playlist> &p = {}) { return {name, songs, p, {}, a.ws}; }
};
}

class BundleTests : public QObject {
    Q_OBJECT
    static QStringList links(const QString &path) { QStringList l; for (const auto &r : medialink::references(opened(path))) l.append(r.path()); return l; }
private slots:
    void playlistTravelsToAnotherComputer()
    {
        const Scratch s;
        Source x(s);
        const QString file = s(u"Sunday.amvonbundle"_s);
        const auto before = fingerprint(x.a.ws.root);
        const auto r = bundles::write(x.bundle(u"Sunday"_s, {}, x.list), file);
        QVERIFY2(r.count(Level::Failed) == 0 && r.count(Level::Note) == 0, qPrintable(r.text()));
        QCOMPARE(fingerprint(x.a.ws.root), before);
        const auto c = bundles::contents(file);
        QCOMPARE(c.songs.size(), 1);
        QCOMPARE(c.songs[0].title, u"Song"_s);
        QCOMPARE(c.songs[0].library, u"Songs"_s);
        QCOMPARE(c.media, 1);
        QCOMPARE(c.macros, 1);
        QCOMPARE(c.playlists, QStringList{u"Sunday"_s});
        const auto original = content(x.path);
        QCOMPARE(ZipReader(file).data(c.songs[0].entry), original); // byte for byte

        QDir(s(u"elsewhere"_s)).removeRecursively(); // the other computer does not have this file
        Place b(s(u"B"_s));
        const auto first = bundles::read(file, {}, ConflictPolicy::Skip, &b.c);
        QVERIFY2(first.count(Level::Failed) == 0, qPrintable(first.text()));
        const QString there = b.songs(u"Song.pro"_s), media = b.ws.mediaPath() + u"/bg.png"_s;
        const auto p = opened(there);
        QCOMPARE(p.raw.string(777), u"keep me"_s);
        QCOMPARE(texts(p), texts(*ProPresentation::parse(original)));
        QCOMPARE(links(there), QStringList{media});
        QCOMPARE(content(media), png());
        QVERIFY(b.ws.macros.items().contains(x.macro));
        for (const auto &m : b.ws.macros.items()) QVERIFY(m.name != u"Unused");
        QVERIFY(std::any_of(b.ws.timers.items().cbegin(), b.ws.timers.items().cend(), [](const TimerSpec &t) { return t.name == u"Break"; }));
        const auto *got = b.ws.playlists.find(x.list.id);
        QVERIFY(got);
        QCOMPARE(got->items[1].content.path, there);
        QCOMPARE(got->items[2].content.path, media);
        QVERIFY(got->items[0] == x.list.items[0]);

        const auto after = fingerprint(b.ws.root).keys();
        const auto again = bundles::read(file, {}, ConflictPolicy::KeepBoth, &b.c);
        QCOMPARE(again.count(Level::Failed), 0);
        QVERIFY(again.text().contains(u"1 already here"));
        QCOMPARE(fingerprint(b.ws.root).keys(), after); // nothing is doubled
        QCOMPARE(b.ws.playlists.items().size(), 1);
    }
    void onTheSameComputerNothingIsRelinked()
    {
        const Scratch s;
        Source x(s);
        Place b(s(u"B"_s));
        bundles::write(x.bundle(u"Song"_s, {x.path}), s(u"Song.amvonbundle"_s));
        bundles::read(s(u"Song.amvonbundle"_s), u"Mine"_s, ConflictPolicy::Skip, &b.c);
        QCOMPARE(content(b.ws.librariesPath() + u"/Mine/Song.pro"_s), content(x.path));
    }
    void conflicts()
    {
        const Scratch s;
        Source x(s);
        const QString file = s(u"Song.amvonbundle"_s);
        bundles::write(x.bundle(u"Song"_s, {x.path}), file);
        struct Case { ConflictPolicy policy; QStringList files; bool changed; };
        for (const auto &t : {Case{ConflictPolicy::Skip, {u"Song.pro"_s}, false}, Case{ConflictPolicy::KeepBoth, {u"Song 2.pro"_s, u"Song.pro"_s}, false}, Case{ConflictPolicy::Replace, {u"Song.pro"_s}, true}}) {
            const QString root = u"W%1"_s.arg(int(t.policy));
            Place c(s(root));
            const QString mine = addPresentation(c.ws, song(u"Song"_s), u"Songs"_s);
            const auto old = content(mine);
            const auto r = bundles::read(file, {}, t.policy, &c.c);
            QCOMPARE(s.files(root + u"/Libraries/Songs"_s), t.files);
            QCOMPARE(content(mine) != old, t.changed);
            QCOMPARE(r.count(Level::Skipped), t.policy == ConflictPolicy::Skip ? 1 : 0);
            if (!t.changed) continue;
            const auto kept = QDir(c.ws.backupsPath()).entryInfoList({u"*.pro"_s}, QDir::Files);
            QCOMPARE(kept.size(), 1);
            QCOMPARE(content(kept[0].filePath()), old); // the replaced one is not lost
        }
    }
    void missingMediaIsReported()
    {
        const Scratch s;
        Source x(s);
        QDir(s(u"elsewhere"_s)).removeRecursively();
        const auto r = bundles::write(x.bundle(u"Song"_s, {x.path, s(u"gone.pro"_s)}), s(u"x.amvonbundle"_s));
        QVERIFY(std::any_of(r.lines.cbegin(), r.lines.cend(), [](const Report::Line &l) { return l.level == Level::Note && l.detail == u"bg.png"; }));
        QVERIFY(std::any_of(r.lines.cbegin(), r.lines.cend(), [](const Report::Line &l) { return l.level == Level::Failed && l.text == u"gone"; }));
        QCOMPARE(failure([&] { bundles::write(x.bundle(u"None"_s, {}), s(u"y.amvonbundle"_s)); }), Failure(Kind::Empty, u"None"_s));
        QVERIFY(!QFileInfo::exists(s(u"y.amvonbundle"_s)));
    }
    void themesTravelToo()
    {
        const Scratch s;
        Source x(s);
        ProTheme::Slide one;
        one.setName(u"One"_s);
        one.setSlide(ProSlide(ProSize{1920, 1080}));
        ProTheme theme;
        theme.slides = {one};
        s.write(u"A/Themes/Quiet/Theme"_s, theme.encoded());
        s.picture(u"A/Themes/Quiet/Assets/wall.png"_s);
        bundles::write({u"Song"_s, {x.path}, {}, {u"Quiet"_s}, x.a.ws}, s(u"x.amvonbundle"_s));
        Place b(s(u"B"_s));
        auto read = [&](ConflictPolicy p) { return bundles::read(s(u"x.amvonbundle"_s), {}, p, &b.c).text(); };
        QVERIFY(read(ConflictPolicy::Skip).contains(u"Theme “Quiet” added"));
        QCOMPARE(content(s(u"B/Themes/Quiet/Assets/wall.png"_s)), png());
        QVERIFY(read(ConflictPolicy::Skip).contains(u"Theme “Quiet” is already here"));
        theme.slides[0].setName(u"Changed"_s);
        s.write(u"B/Themes/Quiet/Theme"_s, theme.encoded());
        QVERIFY(read(ConflictPolicy::Skip).contains(u"Theme “Quiet” differs in Amvon"));
        QVERIFY(read(ConflictPolicy::Replace).contains(u"Theme “Quiet” added"));
        QCOMPARE(s.files(u"B/Backups/Themes"_s).size(), 1);
        QCOMPARE(content(s(u"B/Themes/Quiet/Theme"_s)), content(s(u"A/Themes/Quiet/Theme"_s)));
    }
    void archivesOfOtherPrograms()
    {
        const Scratch s;
        Place b(s(u"B"_s));
        const QString file = zipped(s, {{u"Users/somebody/Songs/Lake.pro"_s, song(u"Lake"_s, u"/Users/somebody/Pictures/lake.png"_s).encoded()}, {u"Users/somebody/Pictures/lake.png"_s, png()}, {u"__MACOSX/._Lake.pro"_s, "\1"}}, u"Lake.probundle"_s);
        const auto c = bundles::contents(file);
        QCOMPARE(c.songs.size(), 1);
        QCOMPARE(c.songs[0].title, u"Lake"_s);
        QCOMPARE(c.media, 1);
        const auto r = bundles::read(file, u"Songs"_s, ConflictPolicy::Skip, &b.c);
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        QCOMPARE(links(b.songs(u"Lake.pro"_s)), QStringList{b.ws.mediaPath() + u"/lake.png"_s});
        // Paths inside such archives are never used, so a hostile one stays inside the library.
        const QString evil = s.write(u"evil.probundle"_s, changed(content(zipped(s, {{u"aa/aa/aa/Evil.pro"_s, song(u"Evil"_s).encoded()}}, u"plain.zip"_s)), "aa/aa/aa/Evil.pro", "../../../Evil.pro"));
        bundles::read(evil, u"Songs"_s, ConflictPolicy::Skip, &b.c);
        QVERIFY(QFileInfo::exists(b.songs(u"Evil.pro"_s)));
        QVERIFY(!QFileInfo::exists(s(u"Evil.pro"_s)));
    }
    void hostileBundles()
    {
        const Scratch s;
        Place b(s(u"B"_s));
        auto wrong = [&](const QString &path) { return failure([&] { bundles::contents(path); }); };
        QCOMPARE(wrong(s.write(u"a.amvonbundle"_s, "text"_ba)), Failure(Kind::NotAnArchive));
        QCOMPARE(wrong(zipped(s, {{u"manifest.json"_s, "{}"}}, u"b.amvonbundle"_s)), Failure(Kind::NotAnArchive));
        QCOMPARE(wrong(zipped(s, {{u"read me.txt"_s, {}}}, u"c.zip"_s)), Failure(Kind::Empty, u"c.zip"_s));
        BundleManifest m;
        m.name = u"Evil"_s;
        m.created = u"2026-01-01T00:00:00Z"_s;
        m.presentations = {{u"Presentations/a.pro"_s, u"../../../Outside"_s}};
        bundles::read(zipped(s, {{u"Presentations/a.pro"_s, song(u"a"_s).encoded()}, {u"manifest.json"_s, m.encoded()}}, u"d.amvonbundle"_s), {}, ConflictPolicy::Skip, &b.c);
        const auto all = fingerprint(s()).keys().filter(u"a.pro"_s);
        QCOMPARE(all.size(), 1);
        QVERIFY2(all[0].startsWith(b.ws.librariesPath()), qPrintable(all[0]));
        QCOMPARE(b.ws.presentations(b.ws.libraries().value(0)).size(), 1); // and to be seen
        m.themes = {u"../../Themes"_s};
        QCOMPARE(wrong(zipped(s, {{u"Presentations/a.pro"_s, song(u"a"_s).encoded()}, {u"manifest.json"_s, m.encoded()}}, u"e.amvonbundle"_s)), Failure(Kind::UnsafePath, u"../../Themes"_s));
        m.themes = {};
        m.version = 99;
        QCOMPARE(wrong(zipped(s, {{u"Presentations/a.pro"_s, {}}, {u"manifest.json"_s, m.encoded()}}, u"f.amvonbundle"_s))->kind, Kind::Newer);
        const auto r = bundles::read(zipped(s, {{u"Presentations/bad.pro"_s, "\xFF\xFF\xFF"}, {u"x.pro"_s, song(u"Good"_s).encoded()}}, u"g.probundle"_s), u"Mixed"_s, ConflictPolicy::Skip, &b.c);
        QCOMPARE(r.count(Level::Failed), 1);
        QVERIFY(QFileInfo::exists(b.ws.librariesPath() + u"/Mixed/x.pro"_s));
    }
    void damagedBundlesNeverCrash()
    {
        const Scratch s;
        Source x(s);
        const QString file = s(u"x.amvonbundle"_s);
        bundles::write(x.bundle(u"Sunday"_s, {}, x.list), file);
        const auto good = content(file);
        Place b(s(u"B"_s));
        quint32 seed = 7;
        for (int k = 0; k < 120; ++k) {
            auto bad = good;
            for (int n = 0; n < 1 + k % 6; ++n) { seed = seed * 1664525 + 1013904223; bad[qsizetype(seed % quint32(bad.size()))] = char(seed >> 24); }
            if (k % 5 == 0) bad.truncate(seed % quint32(bad.size()));
            const QString p = s.write(u"bad.amvonbundle"_s, bad);
            failure([&] { bundles::read(p, {}, ConflictPolicy::Skip, &b.c); });
        }
    }
};
AMVON_TEST(BundleTests)

class FileImportTests : public QObject {
    Q_OBJECT
    static QStringList names(const QStringList &l) { QStringList n; for (const auto &p : l) n.append(QFileInfo(p).fileName()); return n; }
private slots:
    void aPileOfFiles()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        BibleShelf shelf(c.ws.root);
        s.write(u"in/song.txt"_s, u"Title\n\nVerse 1\nA line\n\nChorus\nAnother");
        s.write(u"in/ready.pro"_s, song(u"Ready"_s).encoded());
        s.picture(u"in/a.png"_s);
        s.picture(u"in/b.png"_s);
        s.write(u"in/broken.pdf"_s, "nothing"_ba);
        s.write(u"in/clip.mp4"_s, "x"_ba);
        s.write(u"in/old.ppt"_s, "x"_ba);
        s.write(u"in/.hidden.txt"_s, "x"_ba);
        s.write(u"in/.folder/inside.txt"_s, "x"_ba);
        s.write(u"in/x.usfm"_s, "\\id JHN - Garden\n\\c 1\n\\v 1 River"_ba);
        const auto all = fileimport::expand({s(u"in"_s)});
        QCOMPARE(names(all), (QStringList{u"a.png"_s, u"b.png"_s, u"broken.pdf"_s, u"old.ppt"_s, u"ready.pro"_s, u"song.txt"_s, u"x.usfm"_s}));
        QCOMPARE(fileimport::expand({s(u"in/clip.mp4"_s), s(u"in/clip.mp4"_s)}).size(), 1);
        fileimport::Options o;
        o.library = u"Songs"_s;
        const auto r = fileimport::run(all + QStringList{s(u"in/clip.mp4"_s)}, o, &c.c, &shelf);
        QVERIFY2(r.count(Level::Done) == 4 && r.count(Level::Failed) == 2 && r.count(Level::Skipped) == 1, qPrintable(r.text()));
        QCOMPARE(shelf.list.items().size(), 1);
        QCOMPARE(shelf.list.items()[0].name, u"Garden"_s);
        QCOMPARE(s.files(u"W/Libraries/Songs"_s), (QStringList{u"Title.pro"_s, u"in.pro"_s, u"ready.pro"_s}));
        QVERIFY(!r.opens.isEmpty());
        QCOMPARE(content(c.songs(u"ready.pro"_s)), content(s(u"in/ready.pro"_s)));
        QVERIFY(fileimport::run({s(u"in/ready.pro"_s)}, o, &c.c, &shelf).text().contains(u"already in"));
    }
    void stoppedInTheMiddle()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        QStringList all;
        for (int i = 0; i < 5; ++i) all.append(s.write(u"%1.txt"_s.arg(i), u"Verse 1\nA line"));
        StopSign sign;
        fileimport::Options o;
        o.library = u"Songs"_s;
        const auto r = fileimport::run(all, o, &c.c, nullptr, sign, [&](const Progress &p) { if (p.text.contains(u"2.txt")) sign.stop(); });
        QVERIFY(r.cancelled);
        QVERIFY(r.count(Level::Done) >= 2 && r.count(Level::Done) < 5); // what is done stays and is told
        QCOMPARE(s.files(u"W/Libraries/Songs"_s).size(), r.count(Level::Done));
    }
    void kinds()
    {
        using K = fileimport::Kind;
        const Scratch s;
        QCOMPARE(fileimport::kind(zipped(s, {{u"a/One.pro"_s, song(u"One"_s).encoded()}}, u"songs.zip"_s)), K::Bundle);
        QCOMPARE(fileimport::kind(zipped(s, {{u"a.usfm"_s, {}}}, u"b.zip"_s)), K::Bible);
        QCOMPARE(fileimport::kind(zipped(s, {{u"a.exe"_s, {}}}, u"c.zip"_s)), K::Other);
        const QList<std::pair<QString, K>> l{{u"X.PPTX"_s, K::PowerPoint}, {u"x.amvonbundle"_s, K::Bundle}, {u"x.JPG"_s, K::Picture}, {u"x"_s, K::Other}, {u"x.mov"_s, K::Media}, {u"x.amvonbackup"_s, K::Backup}, {u"bible.db3"_s, K::Bible}, {u"rvmetadata.xml"_s, K::Other}, {u"x.rtf"_s, K::Text}};
        for (const auto &[n, k] : l) QVERIFY2(fileimport::kind(s(n)) == k, qPrintable(n));
    }

    void whereExportsGo()
    {
        using exportrun::singleFile;
        QCOMPARE(singleFile(Format::Pro, 1, false), u"pro"_s);
        QVERIFY(!singleFile(Format::Pro, 1, true));
        QVERIFY(!singleFile(Format::Pdf, 5, false));
        QCOMPARE(singleFile(Format::Pdf, 5, true), u"pdf"_s);
        QCOMPARE(singleFile(Format::Bundle, 5, false), u"amvonbundle"_s);
        QVERIFY(!singleFile(Format::Png, 1, false));
    }
    void severalPresentations()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        QDir().mkpath(s(u"out"_s));
        QList<exportrun::Song> songs{{addPresentation(c.ws, song(u"One"_s), u"Songs"_s), {}}, {addPresentation(c.ws, song(u"Two"_s), u"Songs"_s), {}}, {s(u"absent.pro"_s), {}}};
        ExportOptions o;
        o.width = 320;
        for (const auto f : {Format::Pro, Format::Text, Format::Pdf, Format::Png}) {
            o.format = f;
            const auto r = exportrun::run(songs, {}, o, {}, s(u"out"_s), &c.c);
            QVERIFY2(r.count(Level::Done) == 1 && r.count(Level::Failed) == 1, qPrintable(r.text()));
        }
        QCOMPARE(s.files(u"out"_s), (QStringList{u"One"_s, u"One.pdf"_s, u"One.pro"_s, u"One.txt"_s, u"Two"_s, u"Two.pdf"_s, u"Two.pro"_s, u"Two.txt"_s}));
        QCOMPARE(s.files(u"out/One"_s).size(), 3);
        QCOMPARE(content(s(u"out/One.pro"_s)), content(songs[0].path));
    }
    void aPlaylist()
    {
        const Scratch s;
        Place c(s(u"W"_s));
        QDir().mkpath(s(u"out"_s));
        Playlist p;
        p.name = u"Sunday"_s;
        for (const auto &n : {u"Two"_s, u"One"_s}) { PlaylistItem i; i.name = u"x"_s; i.content = PlaylistItem::Content::presentation(addPresentation(c.ws, song(n), u"Songs"_s), std::nullopt); p.items.append(i); }
        const auto songs = exportrun::songs(p);
        QCOMPARE(songs.size(), 2);
        ExportOptions o;
        o.format = Format::Text;
        QCOMPARE(exportrun::run(songs, p, o, {}, s(u"out/all.txt"_s), &c.c).count(Level::Failed), 0);
        const QString t = QString::fromUtf8(content(s(u"out/all.txt"_s)));
        QVERIFY(t.startsWith(u"Two\n") && t.contains(u"\n\nOne\n"));
        o.format = Format::Pro;
        const auto r = exportrun::run(songs, p, o, {}, s(u"out"_s), &c.c);
        QCOMPARE(s.files(u"out/Sunday"_s), (QStringList{u"01 Two.pro"_s, u"02 One.pro"_s}));
        QCOMPARE(QFileInfo(r.location).fileName(), u"Sunday"_s);
        o.format = Format::Bundle;
        QCOMPARE(exportrun::run(songs, p, o, {}, s(u"out/s.amvonbundle"_s), &c.c).count(Level::Failed), 0);
        const auto b = bundles::contents(s(u"out/s.amvonbundle"_s));
        QCOMPARE(b.playlists, QStringList{u"Sunday"_s});
        QCOMPARE(b.songs.size(), 2);
    }
};
AMVON_TEST(FileImportTests)

#include "ExportTests.moc"
