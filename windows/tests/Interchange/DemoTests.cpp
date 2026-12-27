#include "FakeWorkspace.h"
#include "Interchange/Backup.h"
#include "Interchange/Files/Bundles.h"
#include "Interchange/Files/FileImport.h"
#include "Interchange/Lyrics.h"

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
        BibleShelf shelf(ws.root);
        BackupKeeper keeper(&c.c, &st, &shelf);
        keeper.make(BackupManifest::Kind::Automatic);
        const auto made = keeper.make(BackupManifest::Kind::Manual);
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
};
AMVON_TEST(DemoTests)

#include "DemoTests.moc"
