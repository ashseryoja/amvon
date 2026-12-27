#include "Interchange/ProPresenter/Import.h"
#include "Interchange/Media/MediaLink.h"
#include "FakeWorkspace.h"
#include <QRegularExpression>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using namespace amvon::propresenter;
using Level = Report::Level;

namespace {
template<class L> QStringList namesOf(const L &l) { QStringList n; for (const auto &x : l) n.append(x.name); return n; }
}

class ProPresenterTests : public QObject {
    Q_OBJECT
    static QStringList links(const QByteArray &slide) { QStringList l; for (const auto &r : medialink::references(*WireMessage::parse(slide))) l.append(r.path()); return l; }
private slots:
    void inventoryCountsEverything()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        const auto before = fingerprint(f.source.root);
        const auto i = f.source.inventory();
        QVERIFY(Source::looksLikeWorkspace(f.source.root));
        QCOMPARE(i.presentationCount(), 3);
        QCOMPARE(namesOf(i.libraries), (QStringList{u"Other"_s, u"Songs"_s}));
        QCOMPARE(i.libraries[1].others, QStringList{u"notes.txt"_s});
        QCOMPARE(i.themes, QStringList{u"Plain"_s});
        QCOMPARE(i.missingMacros.size(), 1);
        QCOMPARE(i.missingMacros[0].id, f.lost);
        QCOMPARE(i.missingMacros[0].name, u"Lights"_s);
        QCOMPARE(i.mediaFiles.size(), 1);
        QVERIFY(i.problems.isEmpty() && i.damaged.isEmpty());
        using C = Category;
        const QList<std::pair<C, int>> counts{{C::Macros, 1}, {C::Props, 1}, {C::Timers, 2}, {C::Groups, 2}, {C::Labels, 1}, {C::ClearGroups, 1}, {C::StageLayouts, 1}, {C::Screens, 2}, {C::Playlists, 1}, {C::MediaPlaylists, 1}};
        for (const auto &[c, n] : counts) QVERIFY2(i.counts.value(c) == n, qPrintable(title(c)));
        QCOMPARE(fingerprint(f.source.root), before);
    }
    void whereItIsLookedFor()
    {
        const Scratch s;
        for (const auto &p : {u"Data/ProPresenter/UserWorkspaces/Church"_s, u"Data/ProPresenter/UserWorkspaces/Camp"_s, u"Documents/ProPresenter"_s, u"Disk/Copy"_s}) for (const auto &x : {u"Libraries"_s, u"Configuration"_s}) QDir().mkpath(s(p) + u'/' + x);
        const auto l = Source::discover({s(u"Data/ProPresenter"_s), s(u"Documents/ProPresenter"_s), s(u"Documents/ProPresenter"_s), s(u"Nothing"_s)});
        QStringList names;
        for (const auto &x : l) names.append(x.name());
        QCOMPARE(names, (QStringList{u"Camp"_s, u"Church"_s, u"Documents/ProPresenter"_s}));
        QCOMPARE(Source::inside(s(u"Disk/Copy"_s))->root, s(u"Disk/Copy"_s));
        QCOMPARE(Source::inside(s(u"Disk"_s))->root, s(u"Disk/Copy"_s));
        QVERIFY(!Source::inside(s(u"Data"_s))); // two of them: the user has to say which
        QVERIFY(!Source::inside(s(u"Nothing"_s)));
    }
    void everythingArrives_data()
    {
        QTest::addColumn<QString>("themes");
        QTest::addColumn<QString>("songs");
        QTest::newRow("from this computer") << QString() << u"file:///Users/somebody/Library/PP/Libraries/Songs/"_s;
        QTest::newRow("made on Windows") << u"file:///C:/Users/somebody/Documents/ProPresenter/Themes/"_s << u"file:///C:/Users/somebody/Documents/ProPresenter/Libraries/Songs/"_s;
        QTest::newRow("Windows paths") << u"C:\\Users\\somebody\\Documents\\ProPresenter\\Themes\\"_s << u"C:\\Users\\somebody\\Documents\\ProPresenter\\Libraries\\Songs\\"_s;
    }
    void everythingArrives()
    {
        QFETCH(QString, themes);
        QFETCH(QString, songs);
        const Scratch s;
        const FakeWorkspace f(s, themes, songs);
        Place c(s(u"W"_s));
        auto &ws = c.ws;
        const auto before = fingerprint(f.source.root);
        const auto r = f.run(c);
        QVERIFY2(r.count(Level::Failed) == 0, qPrintable(r.text()));
        QCOMPARE(fingerprint(f.source.root), before);
        for (const auto &n : {u"Songs/One"_s, u"Songs/Two"_s, u"Other/Three"_s}) QCOMPARE(content(ws.librariesPath() + u'/' + n + u".pro"_s), content(f.source.file(u"Libraries/"_s + n + u".pro"_s)));
        QCOMPARE(ws.groupColors.items(), (QList<NamedColor>{{u"Verse"_s, ProColor(1, 0, 0), u"V"_s}, {u"Припев"_s, ProColor(0, 1, 0), {}}}));
        QCOMPARE(namesOf(ws.slideLabels.items()), QStringList{u"Key change"_s});
        QCOMPARE(namesOf(ws.timers.items()), (QStringList{u"Break"_s, u"Evening"_s}));
        QVERIFY(ws.timers.items()[0].kind == TimerSpec::Kind::countdown(300) && ws.timers.items()[0].allowsOverrun);
        QVERIFY(ws.timers.items()[1].kind == TimerSpec::Kind::until(19 * 3600));
        QVERIFY(r.text().contains(u"Strange"));
        QCOMPARE(namesOf(ws.props.items()), QStringList{u"Logo"_s});
        QCOMPARE(links(ws.props.items()[0].slide), QStringList{f.picture});
        const auto words = std::find_if(ws.clearGroups.items().cbegin(), ws.clearGroups.items().cend(), [](const ClearGroupSpec &g) { return g.name == u"Words"; });
        QVERIFY(words != ws.clearGroups.items().cend() && words->layers == (LayerSet{OutputLayer::Slide, OutputLayer::Timers}));
        const auto *m = ws.macros.find(f.macro);
        QVERIFY(m && m->name == u"Lights" && m->collection == u"Service");
        QCOMPARE(m->commands, (QList<Command>{Command::timer(QUuid(f.timer), Command::TimerCommand::Start), Command::clear(OutputLayer::Media), Command::look(QUuid(f.look))}));
        QVERIFY(r.text().contains(u"type 99"));
        const auto *lost = ws.macros.find(f.lost);
        QVERIFY(lost && lost->name == u"Lights" && lost->commands.isEmpty());
        QCOMPARE(namesOf(ws.stageLayouts.items()), QStringList{u"Singer"_s});
        QCOMPARE(ws.stageLayouts.items()[0].boxes.size(), 1);
        QCOMPARE(namesOf(ws.screens.items()), (QStringList{u"Hall"_s, u"Stage"_s}));
        QCOMPARE(ws.screens.items()[0].size, ProSize(1280, 720));
        QCOMPARE(ws.screens.items()[1].stageLayout, std::optional(QUuid(f.layout)));
        // The Look in use comes first, is switched on and keeps the theme slide chosen for the screen.
        QCOMPARE(namesOf(ws.looks.items()), (QStringList{u"Default (in use)"_s, u"Quiet"_s, u"Default"_s}));
        QCOMPARE(c.c.live()->look(), ws.looks.items()[0].id);
        const auto x = ws.looks.items()[0].screens.value(QUuid(f.screen));
        QVERIFY(x.theme && *x.theme == (ThemeReference{u"Plain"_s, f.themeSlide}));
        QVERIFY(x.layers == (LayerSet{OutputLayer::Audio, OutputLayer::Media, OutputLayer::Slide}));
        QCOMPARE(ws.themeSlide(x.theme)->elements().size(), 3);
        const QString paper = medialink::references(ws.theme(u"Plain"_s)->slides[1].raw).first().path();
        QVERIFY2(paper.startsWith(ws.themesPath()) && QFileInfo::exists(paper), qPrintable(paper));
        const auto p = ws.playlists.items().value(0);
        QVERIFY(p.name == u"Sunday" && p.folder == u"Services"_s);
        QCOMPARE(namesOf(p.items), (QStringList{u"Welcome"_s, u"One"_s, u"Gone"_s}));
        QCOMPARE(p.items[1].content.path, ws.librariesPath() + u"/Songs/One.pro"_s);
        QVERIFY(std::any_of(r.lines.cbegin(), r.lines.cend(), [](const Report::Line &l) { return l.detail == u"Gone"; }));
        QCOMPARE(namesOf(ws.media.items()), QStringList{u"Loops"_s});
        QCOMPARE(ws.media.items()[0].items.size(), 1);
        QCOMPARE(ws.media.items()[0].items[0].path, f.picture);
    }
    void somethingIsOnAir()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"W"_s));
        const auto look = c.c.live()->look();
        c.c.live()->setProps({QUuid::createUuid()});
        const auto r = f.run(c);
        QCOMPARE(c.c.live()->look(), look);
        QVERIFY(r.text().contains(u"not switched on"));
    }
    void runningAgain()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        for (const auto policy : {ConflictPolicy::Skip, ConflictPolicy::Replace, ConflictPolicy::KeepBoth}) {
            const QString root = u"W%1"_s.arg(int(policy));
            Place c(s(root));
            auto &ws = c.ws;
            auto again = [&] { return f.run(c, [&](Options &o) { o.policy = policy; }); };
            f.run(c);
            const auto same = fingerprint(ws.root).keys();
            const auto idle = again();
            static const QRegularExpression did(u"\\d (added|copied|replaced)"_s);
            QVERIFY2(!idle.text().contains(did), qPrintable(idle.text()));
            QCOMPARE(fingerprint(ws.root).keys(), same);
            // Now something differs on this side.
            const QString one = c.songs(u"One.pro"_s);
            const auto mine = tests::song(u"Mine"_s).encoded(), theirs = content(f.source.file(u"Libraries/Songs/One.pro"_s));
            s.write(root + u"/Libraries/Songs/One.pro"_s, mine);
            ws.timers.edit([](auto &l) { l[0].name = u"My break"_s; });
            for (int k = 0; k < 2; ++k) QCOMPARE(again().count(Level::Failed), 0); // twice, so copies would pile up if they could
            const auto files = s.files(root + u"/Libraries/Songs"_s);
            const auto now = content(one), timers = namesOf(ws.timers.items()).join(u", "_s).toUtf8();
            switch (policy) {
            case ConflictPolicy::Skip: QCOMPARE(now, mine); QCOMPARE(files, (QStringList{u"One.pro"_s, u"Two.pro"_s})); QCOMPARE(timers, "My break, Evening"_ba); break;
            case ConflictPolicy::Replace: {
                QCOMPARE(now, theirs); QCOMPARE(files, (QStringList{u"One.pro"_s, u"Two.pro"_s})); QCOMPARE(timers, "Break, Evening"_ba);
                const auto old = QDir(ws.backupsPath()).entryInfoList({u"*.pro"_s}, QDir::Files);
                QCOMPARE(old.size(), 1);
                QCOMPARE(content(old[0].filePath()), mine);
                break;
            }
            case ConflictPolicy::KeepBoth: QCOMPARE(now, mine); QCOMPARE(files, (QStringList{u"One 2.pro"_s, u"One.pro"_s, u"Two.pro"_s})); QCOMPARE(timers, "My break, Evening, Break 2"_ba); break;
            }
        }
    }
    void onlyWhatWasChosen()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"W"_s));
        auto &ws = c.ws;
        f.run(c, [](Options &o) { o.categories = {Category::Libraries, Category::Timers}; o.libraries = QSet{u"Other"_s}; });
        QCOMPARE(namesOf(ws.libraries()), (QStringList{u"Default"_s, u"Other"_s}));
        QCOMPARE(ws.timers.items().size(), 2);
        QVERIFY(ws.macros.items().isEmpty() && ws.playlists.items().isEmpty() && ws.themeNames().isEmpty() && ws.props.items().isEmpty());
        QCOMPARE(namesOf(ws.screens.items()), (QStringList{u"Main"_s, u"Stage"_s}));
        Place d(s(u"L"_s));
        f.run(d, [](Options &o) { o.categories = {Category::Looks, Category::Screens}; });
        QCOMPARE(d.ws.themeNames(), QStringList{u"Plain"_s}); // a Look brings its theme along
    }
    void mediaCanComeAlong()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"W"_s));
        const auto r = f.run(c, [](Options &o) { o.copiesMedia = true; });
        const QString copy = c.ws.mediaPath() + u"/lake.png"_s;
        QCOMPARE(r.count(Level::Failed), 0);
        QCOMPARE(content(copy), content(f.picture));
        QCOMPARE(c.ws.media.items()[0].items[0].path, copy);
        QCOMPARE(links(c.ws.props.items()[0].slide), QStringList{copy});
        // Songs are not touched: the picture is found by its name in the media folder.
        QCOMPARE(content(c.songs(u"One.pro"_s)), content(f.source.file(u"Libraries/Songs/One.pro"_s)));
    }
    void stoppedAndStartedAgain()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"W"_s));
        StopSign sign;
        const auto r = import(f.source, f.source.inventory(), {}, &c.c, sign, [&](const Progress &p) { if (p.text.contains(u"Songs")) sign.stop(); });
        QVERIFY(r.cancelled);
        QVERIFY(c.ws.timers.items().isEmpty());
        QCOMPARE(f.run(c).count(Level::Failed), 0);
        QCOMPARE(c.ws.timers.items().size(), 2);
    }
    void damagedFilesAreReported()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"W"_s));
        for (const auto &n : {u"Configuration/Timers"_s, u"Configuration/Workspace"_s, u"Playlists/Library"_s, u"Themes/Plain/Theme"_s}) s.write(u"PP/"_s + n, QByteArray("\xFF\x01\x99\xFF\xFF", 5));
        s.write(u"PP/Libraries/Songs/Two.pro"_s, QByteArray("\x0A\xFF\xFF\xFF", 4));
        const auto i = f.source.inventory();
        QCOMPARE(i.damaged, QStringList{u"Two.pro"_s});
        QVERIFY(i.problems.size() >= 3);
        const auto r = f.run(c);
        QVERIFY2(r.count(Level::Failed) >= 3, qPrintable(r.text()));
        QVERIFY(std::any_of(r.lines.cbegin(), r.lines.cend(), [](const Report::Line &l) { return l.level == Level::Note && l.detail == u"Two.pro"; }));
        QVERIFY(!c.ws.macros.items().isEmpty());
        QCOMPARE(namesOf(c.ws.screens.items()), (QStringList{u"Main"_s, u"Stage"_s}));
    }
    void randomDamageNeverCrashes()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        const QStringList paths{u"Configuration/Macros"_s, u"Configuration/Workspace"_s, u"Configuration/Props"_s, u"Configuration/Stage"_s, u"Configuration/Timers"_s, u"Playlists/Library"_s, u"Playlists/Media"_s};
        QHash<QString, QByteArray> good;
        for (const auto &p : paths) good.insert(p, content(f.source.file(p)));
        quint32 seed = 3;
        for (int k = 0; k < 80; ++k) {
            for (const auto &p : paths) {
                auto d = good.value(p);
                for (int n = 0; n < 1 + k % 5; ++n) { seed = seed * 1664525 + 1013904223; d[qsizetype(seed % quint32(d.size()))] = char(seed >> 24); }
                s.write(u"PP/"_s + p, d);
            }
            f.source.inventory();
        }
        Place c(s(u"W"_s));
        f.run(c);
    }
    void folderInsideItselfIsRefused()
    {
        const Scratch s;
        const FakeWorkspace f(s);
        Place c(s(u"PP/Amvon"_s));
        const auto r = f.run(c);
        QCOMPARE(r.count(Level::Failed), 1);
        QCOMPARE(namesOf(c.ws.libraries()), QStringList{u"Default"_s});
    }
};
AMVON_TEST(ProPresenterTests)

#include "ProPresenterTests.moc"
